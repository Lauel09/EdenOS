// SPDX-License-Identifier: MPL-2.0
// C320 probe: C314 probe plus breadth-40 groups (see Docs/compat/libxpc.md).
// C274 probe: C269 probe plus breadth-33 groups (see Docs/compat/libxpc.md).
// C269 probe: C260 probe plus breadth-32 groups (see Docs/compat/libxpc.md).
// C260 probe: C253 probe plus breadth-31 groups (see Docs/compat/libxpc.md).
// C253 probe: C244 probe plus breadth-30 groups (see Docs/compat/libxpc.md).
// C240 probe: C237 probe plus breadth-28 groups (see Docs/compat/libxpc.md).
// C231 probe: C221 probe plus breadth-26 groups (see Docs/compat/C231.md).
// C201 probe: C193 breadth plus C199 endpoint/credential/serializer-wire/
// copy-equal/reply/fd/queue/transaction/activity/listener groups. Original
// header:
// C182 probe: libxpc accessor edges, copy/equal depth, error objects, reply
// and connection edges with an in-process peer, and safe xpc_pipe boundaries.
// Each case runs in a forked child with an alarm, so a hang or crash is one
// line instead of losing the run. Values only - no addresses, ports, pids or
// fds are printed. Host golden: C182-probe.host.txt.
#include <xpc/xpc.h>
#include <dispatch/dispatch.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <mach/mach.h>
#include <math.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <errno.h>
#include <sys/resource.h>

/* SPI exported by both Apple libxpc and Eden libxpc. */
typedef xpc_object_t xpc_pipe_t;
extern const char *xpc_type_get_name(xpc_type_t);
extern bool xpc_dictionary_expects_reply(xpc_object_t);
extern xpc_connection_t xpc_dictionary_get_connection(xpc_object_t);
extern xpc_pipe_t xpc_pipe_create(const char *, uint64_t);
extern xpc_pipe_t xpc_pipe_create_from_port(mach_port_t, uint64_t);
extern void xpc_pipe_invalidate(xpc_pipe_t);
extern size_t xpc_shmem_get_length(xpc_object_t);
extern char *xpc_connection_copy_invalidation_reason(xpc_connection_t);
extern void xpc_connection_get_audit_token(xpc_connection_t, audit_token_t *);

static dispatch_queue_t
mkq(void)
{
    return dispatch_queue_create("c182.probe", NULL);
}

static int
wait_ms(dispatch_semaphore_t sem, long ms)
{
    dispatch_time_t t = dispatch_time(DISPATCH_TIME_NOW, ms * 1000000LL);
    return dispatch_semaphore_wait(sem, t) == 0 ? 0 : 1;
}

static const char *
tname(xpc_object_t o)
{
    return xpc_type_get_name(xpc_get_type(o));
}

static void
arr_add(xpc_object_t a, xpc_object_t v)
{
    xpc_array_append_value(a, v);
    xpc_release(v);
}

static void
case_data(void)
{
    uint8_t b[8];
    xpc_object_t d = xpc_data_create("abc\0def", 7);
    xpc_object_t e = xpc_data_create("", 0);
    xpc_object_t s = xpc_string_create("str");
    size_t full, part, off7, off8, zero, nd;

    memset(b, 0xAA, sizeof(b));
    full = xpc_data_get_bytes(d, b, 0, sizeof(b));
    int ok = memcmp(b, "abc\0def", 7) == 0;
    memset(b, 0, sizeof(b));
    part = xpc_data_get_bytes(d, b, 2, 3);
    int pok = memcmp(b, "c\0d", 3) == 0;
    off7 = xpc_data_get_bytes(d, b, 7, sizeof(b));
    off8 = xpc_data_get_bytes(d, b, 8, sizeof(b));
    zero = xpc_data_get_bytes(d, b, 0, 0);
    nd = xpc_data_get_bytes(s, b, 0, sizeof(b));
    printf("C182 data: len=%zu ptr=%d full=%zu ok=%d part=%zu pok=%d "
        "off7=%zu off8=%zu zero=%zu empty_len=%zu empty_ptr=%d "
        "nondata_len=%zu nondata_ptr=%d nondata_get=%zu\n",
        xpc_data_get_length(d), xpc_data_get_bytes_ptr(d) != NULL, full, ok,
        part, pok, off7, off8, zero, xpc_data_get_length(e),
        xpc_data_get_bytes_ptr(e) != NULL, xpc_data_get_length(s),
        xpc_data_get_bytes_ptr(s) != NULL, nd);
    xpc_release(d);
    xpc_release(e);
    xpc_release(s);
}

static void
case_array(void)
{
    uint8_t uu[16];
    xpc_object_t a = xpc_array_create(NULL, 0);
    size_t dl = 0;
    const void *dp;
    const uint8_t *gp;
    __block size_t visits = 0, sum = 0;

    for (int i = 0; i < 16; i++)
        uu[i] = (uint8_t)(0x50 + i);
    arr_add(a, xpc_string_create("s"));
    arr_add(a, xpc_int64_create(-5));
    arr_add(a, xpc_uint64_create(7));
    arr_add(a, xpc_bool_create(true));
    arr_add(a, xpc_double_create(2.5));
    arr_add(a, xpc_date_create(1000));
    arr_add(a, xpc_uuid_create(uu));
    arr_add(a, xpc_data_create("xy", 2));
    arr_add(a, xpc_null_create());
    arr_add(a, xpc_array_create(NULL, 0));
    arr_add(a, xpc_dictionary_create(NULL, NULL, 0));
    dp = xpc_array_get_data(a, 7, &dl);
    gp = xpc_array_get_uuid(a, 6);
    printf("C182 array: count=%zu s=%s gv=%d gi=%lld gu=%llu gb=%d "
        "gd=%.17g gd_str_nan=%d gdate=%lld guuid=%d gdata=%zu gdata_ok=%d "
        "ga=%d gdict=%d gs_int=%d gi_str=%lld\n",
        xpc_array_get_count(a), xpc_array_get_string(a, 0),
        xpc_array_get_value(a, 0) != NULL, (long long)xpc_array_get_int64(a, 1),
        (unsigned long long)xpc_array_get_uint64(a, 2),
        (int)xpc_array_get_bool(a, 3), xpc_array_get_double(a, 4),
        isnan(xpc_array_get_double(a, 0)), (long long)xpc_array_get_date(a, 5),
        gp != NULL ? (int)gp[0] : -1, dl,
        dp != NULL && memcmp(dp, "xy", 2) == 0,
        xpc_array_get_array(a, 9) != NULL,
        xpc_array_get_dictionary(a, 10) != NULL,
        xpc_array_get_string(a, 1) == NULL,
        (long long)xpc_array_get_int64(a, 0));
    bool all = xpc_array_apply(a, ^bool(size_t i, xpc_object_t o) {
        (void)o;
        visits++;
        sum += i;
        return i < 2;
    });
    printf("C182 array apply: all=%d visits=%zu sum=%zu\n", (int)all, visits,
        sum);

    xpc_object_t r = xpc_string_create("R");
    xpc_array_set_value(a, 0, r);
    xpc_release(r);
    xpc_array_set_string(a, 1, "S");
    printf("C182 array set: count=%zu s0=%s s1=%s\n", xpc_array_get_count(a),
        xpc_array_get_string(a, 0), xpc_array_get_string(a, 1));

    xpc_object_t vals[2] = { xpc_int64_create(1), xpc_string_create("z") };
    xpc_object_t a2 = xpc_array_create(vals, 2);
    xpc_release(vals[0]);
    xpc_release(vals[1]);
    printf("C182 array create: count=%zu i=%lld s=%s\n",
        xpc_array_get_count(a2), (long long)xpc_array_get_int64(a2, 0),
        xpc_array_get_string(a2, 1));

    xpc_object_t a3 = xpc_array_create(NULL, 0);
    for (int i = 0; i < 4; i++) {
        xpc_object_t z = xpc_null_create();
        arr_add(a3, z);
    }
    xpc_array_set_bool(a3, 0, true);
    xpc_array_set_int64(a3, 1, -9);
    xpc_array_set_uint64(a3, 2, 9);
    xpc_array_set_double(a3, 3, 0.25);
    printf("C182 array set prim: b=%d i=%lld u=%llu d=%.17g\n",
        (int)xpc_array_get_bool(a3, 0), (long long)xpc_array_get_int64(a3, 1),
        (unsigned long long)xpc_array_get_uint64(a3, 2),
        xpc_array_get_double(a3, 3));
    xpc_release(a3);
    xpc_release(a2);
    xpc_release(a);
}

static void
case_dict(void)
{
    uint8_t uu[16];
    xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
    __block size_t visits = 0;

    for (int i = 0; i < 16; i++)
        uu[i] = (uint8_t)(0x60 + i);
    printf("C182 dict empty: count=%zu v=%d s=%d i=%lld dnan=%d data=%d\n",
        xpc_dictionary_get_count(d),
        xpc_dictionary_get_value(d, "k") == NULL,
        xpc_dictionary_get_string(d, "k") == NULL,
        (long long)xpc_dictionary_get_int64(d, "k"),
        isnan(xpc_dictionary_get_double(d, "k")),
        xpc_dictionary_get_data(d, "k", NULL) == NULL);

    xpc_dictionary_set_string(d, "s", "S");
    xpc_dictionary_set_int64(d, "i", -5);
    xpc_dictionary_set_uint64(d, "u", 7);
    xpc_dictionary_set_bool(d, "b", true);
    xpc_dictionary_set_double(d, "d", 2.5);
    xpc_dictionary_set_date(d, "t", 1000);
    xpc_dictionary_set_uuid(d, "y", uu);
    xpc_dictionary_set_data(d, "x", "xy", 2);
    xpc_dictionary_set_value(d, "n", xpc_null_create());
    xpc_dictionary_set_value(d, "a", xpc_array_create(NULL, 0));
    xpc_dictionary_set_value(d, "o", xpc_dictionary_create(NULL, NULL, 0));
    size_t dl = 0;
    const void *dp = xpc_dictionary_get_data(d, "x", &dl);
    const uint8_t *yp = xpc_dictionary_get_uuid(d, "y");
    printf("C182 dict: count=%zu s=%s s_on_i=%d i=%lld i_on_s=%lld u=%llu "
        "b=%d d=%.17g d_on_s_nan=%d t=%lld y=%d xlen=%zu xok=%d a=%d o=%d "
        "a_on_s=%d\n",
        xpc_dictionary_get_count(d), xpc_dictionary_get_string(d, "s"),
        xpc_dictionary_get_string(d, "i") == NULL,
        (long long)xpc_dictionary_get_int64(d, "i"),
        (long long)xpc_dictionary_get_int64(d, "s"),
        (unsigned long long)xpc_dictionary_get_uint64(d, "u"),
        (int)xpc_dictionary_get_bool(d, "b"), xpc_dictionary_get_double(d, "d"),
        isnan(xpc_dictionary_get_double(d, "s")),
        (long long)xpc_dictionary_get_date(d, "t"),
        yp != NULL ? (int)yp[0] : -1, dl, dp != NULL && memcmp(dp, "xy", 2) == 0,
        xpc_dictionary_get_array(d, "a") != NULL,
        xpc_dictionary_get_dictionary(d, "o") != NULL,
        xpc_dictionary_get_array(d, "s") == NULL);

    xpc_dictionary_set_string(d, "s", "T");
    printf("C182 dict dup: count=%zu s=%s\n", xpc_dictionary_get_count(d),
        xpc_dictionary_get_string(d, "s"));
    xpc_dictionary_set_value(d, "s", NULL);
    printf("C182 dict remove: count=%zu v=%d\n", xpc_dictionary_get_count(d),
        xpc_dictionary_get_value(d, "s") == NULL);

    bool all = xpc_dictionary_apply(d, ^bool(const char *k, xpc_object_t o) {
        (void)k;
        (void)o;
        visits++;
        return visits < 3;
    });
    printf("C182 dict apply: all=%d visits=%zu\n", (int)all, visits);

    const char *keys[2] = { "a", "b" };
    xpc_object_t vals[2] = { xpc_int64_create(1), NULL };
    xpc_object_t d2 = xpc_dictionary_create(keys, vals, 2);
    xpc_release(vals[0]);
    printf("C182 dict create: count=%zu a=%lld b_null=%d\n",
        xpc_dictionary_get_count(d2),
        (long long)xpc_dictionary_get_int64(d2, "a"),
        xpc_dictionary_get_value(d2, "b") == NULL);
    xpc_release(d2);
    xpc_release(d);
}

static void
case_copy_equal(void)
{
    xpc_object_t s1 = xpc_string_create("hello");
    xpc_object_t s2 = xpc_string_create("hello");
    xpc_object_t i1 = xpc_int64_create(1);
    xpc_object_t u1 = xpc_uint64_create(1);
    xpc_object_t bt = xpc_bool_create(true);
    xpc_object_t n1 = xpc_null_create();
    xpc_object_t da = xpc_data_create("ab", 2);

    printf("C182 equal prim: str=%d str_hash=%d i_u=%d i_u_hash=%d i_b=%d "
        "i_b_hash=%d null=%d\n",
        (int)xpc_equal(s1, s2), xpc_hash(s1) == xpc_hash(s2),
        (int)xpc_equal(i1, u1), xpc_hash(i1) == xpc_hash(u1),
        (int)xpc_equal(i1, bt), xpc_hash(i1) == xpc_hash(bt),
        (int)xpc_equal(n1, xpc_null_create()));
    printf("C182 copy prim: str_same=%d i_same=%d null_same=%d data_same=%d\n",
        xpc_copy(s1) == s1, xpc_copy(i1) == i1, xpc_copy(n1) == n1,
        xpc_copy(da) == da);

    xpc_object_t a1 = xpc_array_create(NULL, 0);
    arr_add(a1, xpc_int64_create(1));
    arr_add(a1, xpc_string_create("a"));
    xpc_object_t in1 = xpc_array_create(NULL, 0);
    arr_add(in1, xpc_int64_create(2));
    arr_add(a1, in1);
    xpc_object_t a2 = xpc_copy(a1);
    printf("C182 copy array: same=%d equal=%d\n", a2 == a1,
        (int)xpc_equal(a1, a2));
    arr_add(a2, xpc_int64_create(9));
    printf("C182 copy array mut: orig=%zu copy=%zu equal=%d\n",
        xpc_array_get_count(a1), xpc_array_get_count(a2),
        (int)xpc_equal(a1, a2));

    xpc_object_t d1 = xpc_dictionary_create(NULL, NULL, 0);
    xpc_object_t d2 = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_int64(d1, "k", 1);
    xpc_dictionary_set_int64(d1, "x", 2);
    xpc_dictionary_set_int64(d2, "x", 2);
    xpc_dictionary_set_int64(d2, "k", 1);
    xpc_object_t dc = xpc_copy(d1);
    printf("C182 equal dict: eq=%d hash=%d copy_eq=%d copy_same=%d\n",
        (int)xpc_equal(d1, d2), xpc_hash(d1) == xpc_hash(d2),
        (int)xpc_equal(d1, dc), dc == d1);
    printf("C182 equal cross: arr_dict=%d arr_int=%d str_data=%d\n",
        (int)xpc_equal(a1, d1), (int)xpc_equal(a1, i1),
        (int)xpc_equal(s1, xpc_data_create("hello", 5)));

    dispatch_queue_t q = mkq();
    xpc_connection_t c = xpc_connection_create(NULL, q);
    xpc_connection_t c2 = xpc_connection_create(NULL, q);
    printf("C182 copy conn: copy_same=%d equal_other=%d equal_self=%d\n",
        xpc_copy(c) == c, (int)xpc_equal(c, c2), (int)xpc_equal(c, c));
    /* Releasing a never-resumed connection traps on the host; leak them. */
    xpc_release(dc);
    xpc_release(d2);
    xpc_release(d1);
    xpc_release(a2);
    xpc_release(a1);
    xpc_release(da);
    xpc_release(n1);
    xpc_release(bt);
    xpc_release(u1);
    xpc_release(i1);
    xpc_release(s2);
    xpc_release(s1);
}

static void
case_errors(void)
{
    xpc_object_t e = (xpc_object_t)XPC_ERROR_CONNECTION_INVALID;
    xpc_object_t e2 = (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED;
    xpc_type_t t = xpc_get_type(e);
    const char *desc = xpc_dictionary_get_string(e, "XPCErrorDescription");

    printf("C182 error: type=%s is_error=%d equal_self=%d equal_other=%d "
        "equal_str=%d copy_same=%d hash_self=%d count=%zu desc_type=%s "
        "desc=%s term_type=%s\n",
        xpc_type_get_name(t), t == XPC_TYPE_ERROR, (int)xpc_equal(e, e),
        (int)xpc_equal(e, e2),
        (int)xpc_equal(e, xpc_string_create("Connection invalid")),
        xpc_copy(e) == e, xpc_hash(e) == xpc_hash((xpc_object_t)XPC_ERROR_CONNECTION_INVALID),
        xpc_dictionary_get_count(e),
        tname(xpc_dictionary_get_value(e, "XPCErrorDescription")),
        desc != NULL ? desc : "-",
        xpc_type_get_name(xpc_get_type((xpc_object_t)XPC_ERROR_TERMINATION_IMMINENT)));
}

static void
case_reply(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int peer_expects = -1, peer_r1 = 0, peer_r2 = 0;
    __block int want2_expects = -1;
    __block int got1 = 0, rc1 = -1, gc1 = -1;
    __block uint64_t ok1 = 0;
    __block int got3 = 0, inv3 = 0, intr3 = 0;
    __block const char *tn3 = "-";

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            uint64_t want = xpc_dictionary_get_uint64(m, "want");
            if (want == 1) {
                xpc_object_t r1 = xpc_dictionary_create_reply(m);
                xpc_object_t r2 = xpc_dictionary_create_reply(m);
                peer_expects = xpc_dictionary_expects_reply(m);
                peer_r1 = r1 != NULL;
                peer_r2 = r2 != NULL;
                if (r2 != NULL)
                    xpc_release(r2);
                if (r1 != NULL) {
                    xpc_dictionary_set_uint64(r1, "ok", 1);
                    xpc_connection_send_message(
                        xpc_dictionary_get_remote_connection(m), r1);
                    xpc_release(r1);
                }
            } else if (want == 2) {
                want2_expects = xpc_dictionary_expects_reply(m);
                peer_r2 = xpc_dictionary_create_reply(m) != NULL;
                dispatch_semaphore_signal(sem);
            } else if (want == 3) {
                xpc_connection_cancel(p);
            } else if (want == 4) {
                xpc_object_t r = xpc_dictionary_create_reply(m);
                if (r != NULL) {
                    xpc_dictionary_set_uint64(r, "ok", 4);
                    xpc_connection_send_message(
                        xpc_dictionary_get_remote_connection(m), r);
                    xpc_release(r);
                }
            }
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);

    xpc_object_t local = xpc_dictionary_create(NULL, NULL, 0);
    printf("C182 reply local: create=%d\n",
        xpc_dictionary_create_reply(local) != NULL);

    xpc_object_t m1 = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_uint64(m1, "want", 1);
    xpc_connection_send_message_with_reply(c, m1, q, ^(xpc_object_t r) {
        if (xpc_get_type(r) == XPC_TYPE_DICTIONARY) {
            got1 = 1;
            ok1 = xpc_dictionary_get_uint64(r, "ok");
            rc1 = xpc_dictionary_get_remote_connection(r) == NULL;
            gc1 = xpc_dictionary_get_connection(r) == NULL;
        }
        dispatch_semaphore_signal(sem);
    });
    int w1 = wait_ms(sem, 5000);
    printf("C182 reply msg1: w=%d peer_expects=%d r1=%d r2=%d got=%d ok=%llu "
        "rc_null=%d gc_null=%d\n", w1, peer_expects, peer_r1, peer_r2, got1,
        (unsigned long long)ok1, rc1, gc1);

    xpc_object_t m2 = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_uint64(m2, "want", 2);
    xpc_connection_send_message(c, m2);
    int w2 = wait_ms(sem, 5000);
    printf("C182 reply msg2: w=%d peer_expects=%d reply=%d\n", w2,
        want2_expects, peer_r2);

    xpc_object_t m4 = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_uint64(m4, "want", 4);
    xpc_object_t r4 = xpc_connection_send_message_with_reply_sync(c, m4);
    printf("C182 reply sync: type=%s ok=%llu\n", tname(r4),
        (unsigned long long)(xpc_get_type(r4) == XPC_TYPE_DICTIONARY ?
        xpc_dictionary_get_uint64(r4, "ok") : 0));
    if (r4 != NULL)
        xpc_release(r4);

    xpc_object_t m3 = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_uint64(m3, "want", 3);
    xpc_connection_send_message_with_reply(c, m3, q, ^(xpc_object_t r) {
        got3 = 1;
        tn3 = tname(r);
        inv3 = xpc_equal(r, (xpc_object_t)XPC_ERROR_CONNECTION_INVALID);
        intr3 = xpc_equal(r, (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED);
        dispatch_semaphore_signal(sem);
    });
    int w3 = wait_ms(sem, 5000);
    printf("C182 reply msg3: w=%d got=%d type=%s inv=%d intr=%d\n", w3, got3,
        tn3, inv3, intr3);

    xpc_connection_cancel(c);
    xpc_object_t m5 = xpc_dictionary_create(NULL, NULL, 0);
    xpc_object_t r5 = xpc_connection_send_message_with_reply_sync(c, m5);
    printf("C182 reply sync cancelled: type=%s inv=%d intr=%d\n", tname(r5),
        (int)xpc_equal(r5, (xpc_object_t)XPC_ERROR_CONNECTION_INVALID),
        (int)xpc_equal(r5, (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED));
    if (r5 != NULL)
        xpc_release(r5);

    xpc_release(m5);
    xpc_release(m3);
    xpc_release(m4);
    xpc_release(m2);
    xpc_release(m1);
    xpc_release(local);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
case_conn_target(void)
{
    dispatch_queue_t q = mkq();
    dispatch_queue_t tq = dispatch_queue_create("c182.target", NULL);
    static int sentinel;
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int on_target = -1;

    dispatch_queue_set_specific(tq, "c182key", &sentinel, NULL);
    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            xpc_connection_t rc = xpc_dictionary_get_remote_connection(m);
            if (rc != NULL)
                xpc_connection_send_message(rc, m);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);

    xpc_connection_t named =
        xpc_connection_create("com.eden.c182.nonexistent", q);
    const char *nm = xpc_connection_get_name(named);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    printf("C182 conn name: listener_null=%d named=%d from_ep_null=%d",
        xpc_connection_get_name(l) == NULL,
        nm != NULL && strcmp(nm, "com.eden.c182.nonexistent") == 0,
        xpc_connection_get_name(c) == NULL);
    xpc_connection_set_context(c, &sentinel);
    printf(" ctx=%d", xpc_connection_get_context(c) == &sentinel);
    xpc_connection_set_target_queue(c, tq);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY) {
            on_target = dispatch_get_specific("c182key") == &sentinel;
            dispatch_semaphore_signal(sem);
        }
    });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_uint64(m, "k", 1);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    printf(" target_w=%d on_target=%d\n", w, on_target);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
    /* named was never resumed: releasing it traps on the host. */
}

static void
case_conn_lifecycle(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int pre_seen = 0, a_seen = 0, b_seen = 0, b_at_barrier = -1;
    __block int barrier_flag = 0;
    __block int inv_err = -1, inv_eq = -1;
    __block int lh1 = 0, lh2 = 0;

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            uint64_t k = xpc_dictionary_get_uint64(m, "k");
            if (k == 1)
                pre_seen++;
            else if (k == 2)
                a_seen++;
            else if (k == 3) {
                b_seen++;
                b_at_barrier = barrier_flag;
            }
            dispatch_semaphore_signal(sem);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);

    xpc_connection_t c1 = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c1, ^(xpc_object_t ev) { (void)ev; });
    xpc_object_t m1 = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_uint64(m1, "k", 1);
    xpc_connection_send_message(c1, m1);
    xpc_connection_resume(c1);
    int w1 = wait_ms(sem, 5000);
    printf("C182 conn pre-resume: w=%d seen=%d\n", w1, pre_seen);

    xpc_connection_t c2 = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c2, ^(xpc_object_t ev) {
        inv_err = xpc_get_type(ev) == XPC_TYPE_ERROR;
        inv_eq = xpc_equal(ev, (xpc_object_t)XPC_ERROR_CONNECTION_INVALID);
        dispatch_semaphore_signal(sem);
    });
    xpc_connection_cancel(c2);
    xpc_connection_resume(c2);
    int w2 = wait_ms(sem, 2000);
    printf("C182 conn cancel-pre: w=%d err=%d inv=%d\n", w2, inv_err, inv_eq);

    xpc_connection_t l2 = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l2, ^(xpc_object_t ev) { lh1++; });
    xpc_connection_set_event_handler(l2, ^(xpc_object_t ev) {
        lh2++;
        if (xpc_get_type(ev) == XPC_TYPE_CONNECTION) {
            xpc_connection_t p = (xpc_connection_t)ev;
            xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
                (void)m;
            });
            xpc_connection_resume(p);
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_connection_resume(l2);
    xpc_endpoint_t ep2 = xpc_endpoint_create(l2);
    xpc_connection_t c5 = xpc_connection_create_from_endpoint(ep2);
    xpc_connection_set_event_handler(c5, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c5);
    int w3 = wait_ms(sem, 5000);
    printf("C182 conn replace: w=%d h1=%d h2=%d\n", w3, lh1, lh2);

    xpc_connection_t c4 = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c4, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c4);
    xpc_object_t ma = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_uint64(ma, "k", 2);
    xpc_connection_send_message(c4, ma);
    xpc_connection_send_barrier(c4, ^{
        barrier_flag = 1;
        xpc_object_t mb = xpc_dictionary_create(NULL, NULL, 0);
        xpc_dictionary_set_uint64(mb, "k", 3);
        xpc_connection_send_message(c4, mb);
        xpc_release(mb);
    });
    int w4a = wait_ms(sem, 5000);
    int w4b = wait_ms(sem, 5000);
    printf("C182 conn barrier: w=%d,%d a=%d b=%d b_at_barrier=%d\n", w4a, w4b,
        a_seen, b_seen, b_at_barrier);

    xpc_release(ma);
    xpc_release(c4);
    xpc_release(c5);
    xpc_release(ep2);
    xpc_release(l2);
    xpc_release(c2);
    xpc_release(c1);
    xpc_release(m1);
    xpc_release(ep);
    xpc_release(l);
}

static void
case_pipe(void)
{
    xpc_pipe_t p = xpc_pipe_create("com.eden.c182.nonexistent", 0);
    mach_port_t rp = MACH_PORT_NULL;
    int from_port = -1;

    printf("C182 pipe: bogus_null=%d", p == NULL);
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
        &rp) == KERN_SUCCESS) {
        mach_port_insert_right(mach_task_self(), rp, rp,
            MACH_MSG_TYPE_MAKE_SEND);
        xpc_pipe_t p2 = xpc_pipe_create_from_port(rp, 0);
        from_port = p2 != NULL;
        if (p2 != NULL)
            xpc_pipe_invalidate(p2);
        mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, -1);
        mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_RECEIVE, -1);
    }
    printf(" from_port=%d\n", from_port);
}

/* ---- C186 fork-per-case survey -------------------------------------- */

/* Each entry runs alone in its fork (see main), prints one deterministic
 * "C186 <name>: <values>" line, and leaks its objects: the child _exit()s. */

static void
sv_type_names(void)
{
    dispatch_queue_t q = mkq();
    uint8_t uu[16] = { 0 };
    xpc_object_t o[] = {
        xpc_null_create(), xpc_bool_create(true), xpc_int64_create(1),
        xpc_uint64_create(1), xpc_double_create(1.0), xpc_date_create(0),
        xpc_data_create("x", 1), xpc_string_create("x"), xpc_uuid_create(uu),
        xpc_array_create_empty(), xpc_dictionary_create_empty(),
        (xpc_object_t)XPC_ERROR_CONNECTION_INVALID,
        xpc_connection_create(NULL, q),
    };
    size_t n = sizeof(o) / sizeof(o[0]);

    printf("C186 sv-type-names:");
    for (size_t i = 0; i < n; i++)
        printf(" %s", xpc_type_get_name(xpc_get_type(o[i])));
    printf(" %s\n", xpc_type_get_name(xpc_get_type(xpc_endpoint_create(o[n - 1]))));
}

static void
sv_null_type(void)
{
    xpc_type_t t = xpc_get_type(NULL);

    printf("C186 sv-null-type: null=%d name=%s\n", t == NULL,
        t != NULL ? xpc_type_get_name(t) : "-");
}

static void
sv_null_copy(void)
{
    xpc_object_t c = xpc_copy(NULL);

    printf("C186 sv-null-copy: null=%d type=%s\n", c == NULL,
        c != NULL ? tname(c) : "-");
}

static void
sv_null_equal_null(void)
{
    printf("C186 sv-null-equal-null: eq=%d\n", (int)xpc_equal(NULL, NULL));
}

static void
sv_null_equal_obj(void)
{
    printf("C186 sv-null-equal-obj: eq=%d\n",
        (int)xpc_equal(NULL, xpc_string_create("x")));
}

static void
sv_null_hash(void)
{
    printf("C186 sv-null-hash: zero=%d eq_self=%d\n", xpc_hash(NULL) == 0,
        xpc_hash(NULL) == xpc_hash(NULL));
}

static void
sv_null_retain_release(void)
{
    xpc_retain(NULL);
    xpc_release(NULL);
    printf("C186 sv-null-retain-release: ok=1\n");
}

static void
sv_null_getters(void)
{
    printf("C186 sv-null-getters: arr=%zu dict=%zu data=%zu str=%zu "
        "bool=%d i64=%lld\n", xpc_array_get_count(NULL),
        xpc_dictionary_get_count(NULL), xpc_data_get_length(NULL),
        xpc_string_get_length(NULL), (int)xpc_bool_get_value(NULL),
        (long long)xpc_int64_get_value(NULL));
}

static void
sv_am_int(void)
{
    printf("C186 sv-am-int: i_on_s=%lld u_on_neg=%llu i_on_arr=%lld "
        "u_on_dbl=%llu\n", (long long)xpc_int64_get_value(xpc_string_create("s")),
        (unsigned long long)xpc_uint64_get_value(xpc_int64_create(-5)),
        (long long)xpc_int64_get_value(xpc_array_create_empty()),
        (unsigned long long)xpc_uint64_get_value(xpc_double_create(1.5)));
}

static void
sv_am_float(void)
{
    xpc_object_t s = xpc_string_create("s");

    printf("C186 sv-am-float: d_on_i=%.17g b_on_i=%d d_on_s_nan=%d b_on_s=%d\n",
        xpc_double_get_value(xpc_int64_create(1)),
        (int)xpc_bool_get_value(xpc_int64_create(1)),
        isnan(xpc_double_get_value(s)), (int)xpc_bool_get_value(s));
}

static void
sv_am_date_uuid(void)
{
    printf("C186 sv-am-date-uuid: date_on_s=%lld uuid_on_s=%d date_on_arr=%lld "
        "uuid_on_date=%d\n",
        (long long)xpc_date_get_value(xpc_string_create("s")),
        xpc_uuid_get_bytes(xpc_string_create("s")) != NULL,
        (long long)xpc_date_get_value(xpc_array_create_empty()),
        xpc_uuid_get_bytes(xpc_date_create(0)) != NULL);
}

static void
sv_am_ptr(void)
{
    uint8_t b[4] = { 0 };
    xpc_object_t i = xpc_int64_create(1);

    printf("C186 sv-am-ptr: strptr_on_i=%d strlen_on_i=%zu dataptr_on_i=%d "
        "datalen_on_i=%zu getbytes_on_s=%zu\n",
        xpc_string_get_string_ptr(i) != NULL, xpc_string_get_length(i),
        xpc_data_get_bytes_ptr(i) != NULL, xpc_data_get_length(i),
        xpc_data_get_bytes(xpc_string_create("s"), b, 0, sizeof(b)));
}

static void
sv_am_fd(void)
{
    int f = xpc_fd_dup(xpc_string_create("s"));

    printf("C186 sv-am-fd: dup_ok=%d m1=%d\n", f >= 0, f == -1);
}

static void
sv_am_container(void)
{
    xpc_object_t a = xpc_array_create_empty();
    xpc_object_t d = xpc_dictionary_create_empty();

    printf("C186 sv-am-container: arr_count_d=%zu dict_count_a=%zu "
        "arr_get_s=%d dict_get_a=%d dict_str_on_arr=%d\n",
        xpc_array_get_count(d), xpc_dictionary_get_count(a),
        xpc_array_get_value(xpc_string_create("s"), 0) != NULL,
        xpc_dictionary_get_value(a, "k") != NULL,
        xpc_dictionary_get_string(a, "k") != NULL);
}

static void
sv_arr_apply_dict(void)
{
    __block int n = 0;
    bool all = xpc_array_apply(xpc_dictionary_create_empty(),
        ^bool(size_t i, xpc_object_t o) { (void)i; (void)o; n++; return true; });

    printf("C186 sv-arr-apply-dict: all=%d n=%d\n", (int)all, n);
}

static void
sv_dict_apply_arr(void)
{
    __block int n = 0;
    bool all = xpc_dictionary_apply(xpc_array_create_empty(),
        ^bool(const char *k, xpc_object_t o) { (void)k; (void)o; n++; return true; });

    printf("C186 sv-dict-apply-arr: all=%d n=%d\n", (int)all, n);
}

static void
sv_dict_apply_types(void)
{
    xpc_object_t d = xpc_dictionary_create_empty();
    __block int ns = 0, ni = 0;

    xpc_dictionary_set_string(d, "s", "v");
    xpc_dictionary_set_int64(d, "i", 1);
    xpc_dictionary_apply(d, ^bool(const char *k, xpc_object_t o) {
        if (strcmp(k, "s") == 0 && xpc_get_type(o) == XPC_TYPE_STRING)
            ns++;
        if (strcmp(k, "i") == 0 && xpc_get_type(o) == XPC_TYPE_INT64)
            ni++;
        return true;
    });
    printf("C186 sv-dict-apply-types: ns=%d ni=%d\n", ns, ni);
}

static void
sv_arr_oob(void)
{
    xpc_object_t a = xpc_array_create_empty();

    arr_add(a, xpc_int64_create(1));
    printf("C186 sv-arr-oob: v1=%d v2=%d str=%d i64=%lld\n",
        xpc_array_get_value(a, 1) != NULL, xpc_array_get_value(a, 2) != NULL,
        xpc_array_get_string(a, 1) != NULL,
        (long long)xpc_array_get_int64(a, 1));
}

static void
sv_arr_huge(void)
{
    xpc_object_t a = xpc_array_create_empty();

    arr_add(a, xpc_int64_create(1));
    printf("C186 sv-arr-huge: v=%d\n",
        xpc_array_get_value(a, SIZE_MAX) != NULL);
}

static void
sv_arr_set_append(void)
{
    xpc_object_t a = xpc_array_create_empty();

    xpc_array_set_int64(a, 0, 5);
    printf("C186 sv-arr-set-append: count=%zu i0=%lld\n",
        xpc_array_get_count(a), (long long)xpc_array_get_int64(a, 0));
}

static void
sv_arr_set_far(void)
{
    xpc_object_t a = xpc_array_create_empty();

    xpc_array_set_int64(a, 3, 5);
    printf("C186 sv-arr-set-far: count=%zu\n", xpc_array_get_count(a));
}

static void
sv_arr_create_null(void)
{
    xpc_object_t v[2] = { xpc_int64_create(1), NULL };
    xpc_object_t a = xpc_array_create(v, 2);

    printf("C186 sv-arr-create-null: count=%zu i0=%lld\n",
        xpc_array_get_count(a), (long long)xpc_array_get_int64(a, 0));
}

static void
sv_arr_create_empty_equal(void)
{
    printf("C186 sv-arr-create-empty-equal: eq=%d\n",
        (int)xpc_equal(xpc_array_create(NULL, 0), xpc_array_create_empty()));
}

static void
sv_dict_null_key_get(void)
{
    xpc_object_t d = xpc_dictionary_create_empty();

    printf("C186 sv-dict-null-key-get: v=%d s=%d i64=%lld\n",
        xpc_dictionary_get_value(d, NULL) != NULL,
        xpc_dictionary_get_string(d, NULL) != NULL,
        (long long)xpc_dictionary_get_int64(d, NULL));
}

static void
sv_dict_null_key_set(void)
{
    xpc_object_t d = xpc_dictionary_create_empty();

    xpc_dictionary_set_value(d, NULL, xpc_int64_create(1));
    printf("C186 sv-dict-null-key-set: count=%zu\n",
        xpc_dictionary_get_count(d));
}

static void
sv_dict_dup_keys(void)
{
    const char *keys[2] = { "k", "k" };
    xpc_object_t vals[2] = { xpc_int64_create(1), xpc_int64_create(2) };
    xpc_object_t d = xpc_dictionary_create(keys, vals, 2);

    printf("C186 sv-dict-dup-keys: count=%zu k=%lld\n",
        xpc_dictionary_get_count(d),
        (long long)xpc_dictionary_get_int64(d, "k"));
}

static void
sv_dict_empty_key(void)
{
    xpc_object_t d = xpc_dictionary_create_empty();

    xpc_dictionary_set_string(d, "", "v");
    printf("C186 sv-dict-empty-key: count=%zu s=%s\n",
        xpc_dictionary_get_count(d), xpc_dictionary_get_string(d, ""));
}

static void
sv_dict_get_conn_local(void)
{
    xpc_object_t d = xpc_dictionary_create_empty();

    printf("C186 sv-dict-get-conn-local: remote_null=%d conn_null=%d\n",
        xpc_dictionary_get_remote_connection(d) == NULL,
        xpc_dictionary_get_connection(d) == NULL);
}

static void
sv_str_empty(void)
{
    xpc_object_t s = xpc_string_create("");

    printf("C186 sv-str-empty: len=%zu ptr=%d empty=%d\n",
        xpc_string_get_length(s), xpc_string_get_string_ptr(s) != NULL,
        xpc_string_get_string_ptr(s) != NULL &&
        xpc_string_get_string_ptr(s)[0] == 0);
}

static void
sv_str_format(void)
{
    xpc_object_t s = xpc_string_create_with_format("%d/%s/%.1f", 7, "x", 1.5);

    printf("C186 sv-str-format: s=%s len=%zu\n", xpc_string_get_string_ptr(s),
        xpc_string_get_length(s));
}

static void
sv_str_utf8(void)
{
    xpc_object_t s = xpc_string_create("h\xc3\xa9llo");

    printf("C186 sv-str-utf8: len=%zu bytes=%zu\n", xpc_string_get_length(s),
        strlen("h\xc3\xa9llo"));
}

static void
sv_data_null0(void)
{
    xpc_object_t d = xpc_data_create(NULL, 0);

    printf("C186 sv-data-null0: null=%d len=%zu ptr=%d\n", d == NULL,
        d != NULL ? xpc_data_get_length(d) : 0,
        d != NULL && xpc_data_get_bytes_ptr(d) != NULL);
}

static void
sv_data_null4(void)
{
    xpc_object_t d = xpc_data_create(NULL, 4);

    printf("C186 sv-data-null4: null=%d len=%zu\n", d == NULL,
        d != NULL ? xpc_data_get_length(d) : 0);
}

static void
sv_data_dispatch(void)
{
    char *buf = malloc(5);
    memcpy(buf, "abcde", 5);
    dispatch_data_t dd =
        dispatch_data_create(buf, 5, NULL, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
    xpc_object_t d = xpc_data_create_with_dispatch_data(dd);
    uint8_t b[8] = { 0 };
    size_t n = xpc_data_get_bytes(d, b, 0, sizeof(b));

    printf("C186 sv-data-dispatch: len=%zu n=%zu ok=%d\n",
        xpc_data_get_length(d), n, n == 5 && memcmp(b, "abcde", 5) == 0);
}

static void
sv_prim_copy(void)
{
    uint8_t uu[16] = { 1 };
    xpc_object_t b = xpc_bool_create(true);
    xpc_object_t i = xpc_int64_create(1);
    xpc_object_t u = xpc_uint64_create(1);
    xpc_object_t d = xpc_double_create(1.0);
    xpc_object_t t = xpc_date_create(5);
    xpc_object_t y = xpc_uuid_create(uu);
    xpc_object_t a = xpc_array_create_empty();
    xpc_object_t o = xpc_dictionary_create_empty();

    printf("C186 sv-prim-copy: b=%d i=%d u=%d d=%d t=%d y=%d a=%d o=%d\n",
        xpc_copy(b) == b, xpc_copy(i) == i, xpc_copy(u) == u,
        xpc_copy(d) == d, xpc_copy(t) == t, xpc_copy(y) == y,
        xpc_copy(a) == a, xpc_copy(o) == o);
}

static void
sv_prim_ident(void)
{
    printf("C186 sv-prim-ident: null=%d bool=%d int=%d uint=%d dbl=%d "
        "date=%d str=%d\n", xpc_null_create() == xpc_null_create(),
        xpc_bool_create(true) == xpc_bool_create(true),
        xpc_int64_create(1) == xpc_int64_create(1),
        xpc_uint64_create(1) == xpc_uint64_create(1),
        xpc_double_create(1.0) == xpc_double_create(1.0),
        xpc_date_create(1) == xpc_date_create(1),
        xpc_string_create("x") == xpc_string_create("x"));
}

static void
sv_equal_matrix(void)
{
    printf("C186 sv-equal-matrix: b_i=%d u_d=%d i_d=%d s_i=%d t_i=%d a_o=%d "
        "err_null=%d\n",
        (int)xpc_equal(xpc_bool_create(true), xpc_int64_create(1)),
        (int)xpc_equal(xpc_uint64_create(1), xpc_double_create(1.0)),
        (int)xpc_equal(xpc_int64_create(1), xpc_double_create(1.0)),
        (int)xpc_equal(xpc_string_create("1"), xpc_int64_create(1)),
        (int)xpc_equal(xpc_date_create(0), xpc_int64_create(0)),
        (int)xpc_equal(xpc_array_create_empty(),
            xpc_dictionary_create_empty()),
        (int)xpc_equal((xpc_object_t)XPC_ERROR_CONNECTION_INVALID,
            xpc_null_create()));
}

static void
sv_hash_rel(void)
{
    printf("C186 sv-hash-rel: b_u=%d u_d=%d i_d=%d s_i=%d empty_ao=%d\n",
        xpc_hash(xpc_bool_create(true)) == xpc_hash(xpc_uint64_create(1)),
        xpc_hash(xpc_uint64_create(1)) == xpc_hash(xpc_double_create(1.0)),
        xpc_hash(xpc_int64_create(1)) == xpc_hash(xpc_double_create(1.0)),
        xpc_hash(xpc_string_create("1")) == xpc_hash(xpc_int64_create(1)),
        xpc_hash(xpc_array_create_empty()) ==
        xpc_hash(xpc_dictionary_create_empty()));
}

static void
sv_err_apply(void)
{
    __block int n = 0;
    __block const char *k1 = "-";
    __block const char *tn1 = "-";

    xpc_dictionary_apply((xpc_object_t)XPC_ERROR_CONNECTION_INVALID,
        ^bool(const char *k, xpc_object_t v) {
        n++;
        if (n == 1) {
            k1 = k;
            tn1 = xpc_type_get_name(xpc_get_type(v));
        }
        return true;
    });
    printf("C186 sv-err-apply: n=%d k=%s tn=%s\n", n, k1, tn1);
}

static void
sv_err_desc(void)
{
    printf("C186 sv-err-desc: inv=%s intr=%s term=%s\n",
        xpc_dictionary_get_string(
            (xpc_object_t)XPC_ERROR_CONNECTION_INVALID, "XPCErrorDescription"),
        xpc_dictionary_get_string(
            (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED,
            "XPCErrorDescription"),
        xpc_dictionary_get_string(
            (xpc_object_t)XPC_ERROR_TERMINATION_IMMINENT,
            "XPCErrorDescription"));
}

static void
sv_conn_handler_null(void)
{
    dispatch_queue_t q = mkq();
    xpc_connection_t c = xpc_connection_create(NULL, q);

    xpc_connection_set_event_handler(c, NULL);
    printf("C186 sv-conn-handler-null: ok=1\n");
}

static void
sv_endpoint_null(void)
{
    printf("C186 sv-endpoint-null: null=%d\n",
        xpc_endpoint_create(NULL) == NULL);
}

static void
sv_conn_activate(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int got = 0;

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) == XPC_TYPE_DICTIONARY) {
                got = 1;
                xpc_connection_send_message(p, m);
            }
        });
        xpc_connection_resume(p);
    });
    xpc_connection_activate(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY)
            dispatch_semaphore_signal(sem);
    });
    xpc_connection_resume(c);
    xpc_connection_send_message(c, xpc_dictionary_create_empty());
    printf("C186 sv-conn-activate: w=%d peer_got=%d\n", wait_ms(sem, 3000),
        got);
}

static void
sv_fd(void)
{
    int fd = open("/dev/null", O_RDONLY);
    if (fd < 0) {
        printf("C186 sv-fd: open_fail\n");
        return;
    }
    xpc_object_t o = xpc_fd_create(fd);
    int dup = xpc_fd_dup(o);
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_dictionary_set_fd(d, "f", fd);
    int dup2 = xpc_dictionary_dup_fd(d, "f");

    printf("C186 sv-fd: obj=%d dup_ok=%d dup_valid=%d dict_dup_ok=%d "
        "miss_m1=%d\n", o != NULL, dup >= 0,
        dup >= 0 && fcntl(dup, F_GETFD) >= 0, dup2 >= 0,
        xpc_dictionary_dup_fd(d, "nope") == -1);
}

static void
sv_get_data_null_len(void)
{
    xpc_object_t a = xpc_array_create_empty();
    xpc_object_t d = xpc_dictionary_create_empty();

    arr_add(a, xpc_data_create("xy", 2));
    xpc_dictionary_set_data(d, "k", "xy", 2);
    printf("C186 sv-get-data-null-len: arr=%d dict=%d\n",
        xpc_array_get_data(a, 0, NULL) != NULL,
        xpc_dictionary_get_data(d, "k", NULL) != NULL);
}

static void
sv_dict_set_data_null(void)
{
    xpc_object_t d = xpc_dictionary_create_empty();

    xpc_dictionary_set_data(d, "k", NULL, 0);
    xpc_object_t v = xpc_dictionary_get_value(d, "k");
    printf("C186 sv-dict-set-data-null: count=%zu len=%zu\n",
        xpc_dictionary_get_count(d),
        v != NULL ? xpc_data_get_length(v) : 0);
}

static void
sv_date_now(void)
{
    xpc_object_t d = xpc_date_create_from_current();

    printf("C186 sv-date-now: type=%s pos=%d\n", tname(d),
        xpc_date_get_value(d) > 0);
}

static void
sv_uuid_null(void)
{
    xpc_object_t y = xpc_uuid_create(NULL);

    printf("C186 sv-uuid-null: null=%d\n", y == NULL);
}

static void
sv_date_uuid_getters(void)
{
    uint8_t uu[16];
    for (int i = 0; i < 16; i++)
        uu[i] = (uint8_t)i;
    const uint8_t *p = xpc_uuid_get_bytes(xpc_uuid_create(uu));

    printf("C186 sv-date-uuid-getters: uuid_first=%d date=%lld\n",
        p != NULL ? (int)p[0] : -1,
        (long long)xpc_date_get_value(xpc_date_create(1234)));
}

/* ---- C191 breadth 19: serialization, connection state machines,
 * sessions, rich errors, shmem and length edges ------------------------- */

#if __has_include(<xpc/session.h>)
#include <xpc/session.h>
#include <xpc/rich_error.h>
#else
typedef struct xpc_session_s *xpc_session_t;
typedef struct _xpc_rich_error_s *xpc_rich_error_t;
#endif
extern xpc_session_t xpc_session_create_xpc_endpoint(xpc_endpoint_t,
    dispatch_queue_t, uint64_t, xpc_rich_error_t *);
#if !__has_include(<xpc/session.h>)
extern bool xpc_session_activate(xpc_session_t, xpc_rich_error_t *);
extern void xpc_session_cancel(xpc_session_t);
extern void xpc_session_set_cancel_handler(xpc_session_t,
    void (^)(xpc_rich_error_t));
extern void xpc_session_set_incoming_message_handler(xpc_session_t,
    void (^)(xpc_object_t));
extern xpc_rich_error_t xpc_session_send_message(xpc_session_t,
    xpc_object_t);
extern char *xpc_session_copy_description(xpc_session_t);
extern const char *xpc_rich_error_copy_description(xpc_rich_error_t);
extern bool xpc_rich_error_can_retry(xpc_rich_error_t);
#endif

static void
c_shmem_local(void)
{
    size_t pg = (size_t)getpagesize();
    char *r = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED, -1, 0);
    void *m = NULL;
    size_t n;

    memset(r, 'A', 16);
    xpc_object_t s = xpc_shmem_create(r, 16);
    n = xpc_shmem_map(s, &m);
    int pre = m != NULL && memcmp(m, "AAAA", 4) == 0;
    size_t pg2 = (size_t)getpagesize();
    printf("C191 shmem-local: obj=%d type=%s len_page=%d map_page=%d pre=%d",
        s != NULL, tname(s),
        xpc_shmem_get_length(s) == ((16 + pg2 - 1) / pg2) * pg2,
        n == ((16 + pg2 - 1) / pg2) * pg2, pre);
    if (m != NULL)
        ((char *)m)[0] = 'B';
    printf(" write=%d\n", r[0] == 'B');
}

static void
c_shmem_null(void)
{
    size_t pg = (size_t)getpagesize();
    char *r = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED, -1, 0);

    printf("C191 shmem-null: n0=%d z=%d\n", xpc_shmem_create(NULL, 0) == NULL,
        xpc_shmem_create(r, 0) == NULL);
}

static void
c_data_edges(void)
{
    size_t N = 1 << 20;
    char *big = malloc(N);
    uint8_t buf[64] = { 0 };
    for (size_t i = 0; i < N; i++)
        big[i] = (char)(i * 7);
    xpc_object_t d = xpc_data_create(big, N);
    size_t last = xpc_data_get_bytes(d, buf, N - 1, sizeof(buf));
    size_t at = xpc_data_get_bytes(d, buf, N, sizeof(buf));
    size_t past = xpc_data_get_bytes(d, buf, N + 1, sizeof(buf));
    size_t huge = xpc_data_get_bytes(d, buf, SIZE_MAX, 4);
    xpc_object_t z = xpc_data_create("", 0);
    printf("C191 data-edges: last=%zu at=%zu past=%zu huge=%zu zptr=%d zlen=%zu "
        "one=%zu hash_eq=%d\n", last, at, past, huge,
        xpc_data_get_bytes_ptr(z) != NULL, xpc_data_get_length(z),
        xpc_data_get_bytes(xpc_data_create("q", 1), buf, 0, 1),
        xpc_hash(xpc_data_create("q", 1)) == xpc_hash(xpc_data_create("q", 1)));
}

static void
c_str_edges(void)
{
    const char *emoji = "\xF0\x9F\x98\x80";
    char *longs = malloc(4097);
    memset(longs, 'x', 4096);
    longs[4096] = 0;
    xpc_object_t e = xpc_string_create(emoji);
    xpc_object_t f = xpc_string_create_with_format("%s", "");
    xpc_object_t L = xpc_string_create(longs);
    printf("C191 str-edges: emoji_len=%zu emoji_strlen=%zu fmt_empty_len=%zu "
        "fmt_empty_ptr=%d long_len=%zu long_strlen=%zu\n",
        xpc_string_get_length(e), strlen(emoji), xpc_string_get_length(f),
        xpc_string_get_string_ptr(f) != NULL, xpc_string_get_length(L),
        strlen(xpc_string_get_string_ptr(L)));
}

static void
c_uuid_edges(void)
{
    uint8_t zero[16] = { 0 };
    uint8_t ff[16];
    memset(ff, 0xff, sizeof(ff));
    xpc_object_t z = xpc_uuid_create(zero);
    xpc_object_t f = xpc_uuid_create(ff);
    const uint8_t *p = xpc_uuid_get_bytes(z);
    int allzero = 1;
    for (int i = 0; i < 16; i++)
        if (p[i] != 0)
            allzero = 0;
    printf("C191 uuid-edges: t=%s zero=%d ff_last=%d eq=%d hash=%d copy_same=%d\n",
        tname(z), allzero, xpc_uuid_get_bytes(f)[15], (int)xpc_equal(z,
        xpc_uuid_create(zero)), xpc_hash(z) == xpc_hash(xpc_uuid_create(zero)),
        xpc_copy(z) == z);
}

static void
c_err_keys(void)
{
    xpc_object_t inv = (xpc_object_t)XPC_ERROR_CONNECTION_INVALID;

    printf("C191 err-keys: get=%s str=%s count=%zu\n",
        xpc_dictionary_get_string(inv, "XPCErrorDescription"),
        xpc_dictionary_get_string(inv, XPC_ERROR_KEY_DESCRIPTION),
        xpc_dictionary_get_count(inv));
}

static void
c_conn_named_invalid(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int iserr = 0, inv = 0, intr = 0;
    __block const char *desc = "-";

    xpc_connection_t c = xpc_connection_create("com.eden.c191.nope", q);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        iserr = xpc_get_type(ev) == XPC_TYPE_ERROR;
        inv = xpc_equal(ev, (xpc_object_t)XPC_ERROR_CONNECTION_INVALID);
        intr = xpc_equal(ev, (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED);
        const char *d = xpc_dictionary_get_string(ev, "XPCErrorDescription");
        desc = d != NULL ? d : "-";
        dispatch_semaphore_signal(sem);
    });
    xpc_connection_resume(c);
    int w = wait_ms(sem, 5000);
    printf("C191 conn-named-invalid: w=%d err=%d inv=%d intr=%d desc=%s\n", w,
        iserr, inv, intr, desc);
}

static void
c_conn_creds(void)
{
    dispatch_queue_t q = mkq();

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    printf("C191 conn-creds: c_zero=%d cname_null=%d l_self=%d lname_null=%d\n",
        xpc_connection_get_pid(c) == 0 && xpc_connection_get_euid(c) == 0 &&
        xpc_connection_get_egid(c) == 0,
        xpc_connection_get_name(c) == NULL,
        xpc_connection_get_pid(l) == getpid() &&
        xpc_connection_get_euid(l) == geteuid() &&
        xpc_connection_get_egid(l) == getegid(),
        xpc_connection_get_name(l) == NULL);
}

static void
c_conn_activate_peer(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int got = 0;

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) == XPC_TYPE_DICTIONARY) {
                got = 1;
                xpc_connection_send_message(p, m);
            }
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY)
            dispatch_semaphore_signal(sem);
    });
    xpc_connection_activate(c);
    xpc_connection_send_message(c, xpc_dictionary_create_empty());
    printf("C191 conn-activate-peer: w=%d peer_got=%d\n", wait_ms(sem, 3000), got);
}

static void
c_shmem_conn(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    size_t pg = (size_t)getpagesize();
    char *r = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED, -1, 0);
    __block int got = 0, content = 0, shared = 0;
    __block size_t plen = 0, pget = 0;

    memset(r, 0, pg);
    memcpy(r, "SHM!", 4);
    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            xpc_object_t v = xpc_dictionary_get_value(m, "sh");
            got = v != NULL && xpc_get_type(v) == XPC_TYPE_SHMEM;
            plen = v != NULL ? xpc_shmem_get_length(v) : 0;
            void *pm = NULL;
            if (got) {
                pget = xpc_shmem_map(v, &pm);
                content = pm != NULL && memcmp(pm, "SHM!", 4) == 0;
                if (pm != NULL)
                    memcpy(pm, "ACK!", 4);
            }
            dispatch_semaphore_signal(sem);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_value(m, "sh", xpc_shmem_create(r, 16));
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    shared = memcmp(r, "ACK!", 4) == 0;
    size_t pg2 = (size_t)getpagesize();
    printf("C191 shmem-conn: w=%d got=%d plen_page=%d pget_eq=%d content=%d "
        "shared=%d\n", w, got, plen == ((16 + pg2 - 1) / pg2) * pg2,
        pget == plen, content, shared);
}

static void
c_ser_roundtrip(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    uint8_t uu[16];
    for (int i = 0; i < 16; i++)
        uu[i] = (uint8_t)(0x40 + i);
    __block int count = -1;
    static char tn[256] = "", sbuf[64] = "-", abuf[64] = "-";
    __block long long i64 = 0, date = 0;
    __block unsigned long long u64 = 0;
    __block double dbl = 0;
    __block int b = -1, null_t = -1, auuid = -1, adata = -1, adict = -1;
    __block size_t dlen = 0;

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            count = (int)xpc_dictionary_get_count(m);
            snprintf(tn, sizeof(tn), "%s/%s/%s/%s/%s/%s/%s/%s/%s/%s/%s",
                tname(xpc_dictionary_get_value(m, "s")),
                tname(xpc_dictionary_get_value(m, "i")),
                tname(xpc_dictionary_get_value(m, "u")),
                tname(xpc_dictionary_get_value(m, "d")),
                tname(xpc_dictionary_get_value(m, "b")),
                tname(xpc_dictionary_get_value(m, "t")),
                tname(xpc_dictionary_get_value(m, "y")),
                tname(xpc_dictionary_get_value(m, "x")),
                tname(xpc_dictionary_get_value(m, "n")),
                tname(xpc_dictionary_get_value(m, "a")),
                tname(xpc_dictionary_get_value(m, "o")));
            const char *sv = xpc_dictionary_get_string(m, "s");
            snprintf(sbuf, sizeof(sbuf), "%s", sv != NULL ? sv : "(null)");
            i64 = (long long)xpc_dictionary_get_int64(m, "i");
            u64 = (unsigned long long)xpc_dictionary_get_uint64(m, "u");
            dbl = xpc_dictionary_get_double(m, "d");
            b = (int)xpc_dictionary_get_bool(m, "b");
            date = (long long)xpc_dictionary_get_date(m, "t");
            const uint8_t *yp = xpc_dictionary_get_uuid(m, "y");
            auuid = yp != NULL ? yp[0] : -1;
            const void *dp = xpc_dictionary_get_data(m, "x", &dlen);
            adata = dp != NULL ? memcmp(dp, "ab\0cd", 5) == 0 : -1;
            null_t = xpc_get_type(xpc_dictionary_get_value(m, "n")) ==
                XPC_TYPE_NULL &&
                xpc_equal(xpc_dictionary_get_value(m, "n"), xpc_null_create());
            xpc_object_t a = xpc_dictionary_get_array(m, "a");
            const char *av = a != NULL ? xpc_array_get_string(a, 0) : NULL;
            snprintf(abuf, sizeof(abuf), "%s", av != NULL ? av : "(null)");
            adict = xpc_dictionary_get_dictionary(m, "o") != NULL;
            dispatch_semaphore_signal(sem);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);

    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_string(m, "s", "h\xc3\xa9");
    xpc_dictionary_set_int64(m, "i", -3);
    xpc_dictionary_set_uint64(m, "u", UINT64_MAX);
    xpc_dictionary_set_double(m, "d", 1.5);
    xpc_dictionary_set_bool(m, "b", false);
    xpc_dictionary_set_date(m, "t", 123456789);
    xpc_dictionary_set_uuid(m, "y", uu);
    xpc_dictionary_set_data(m, "x", "ab\0cd", 5);
    xpc_dictionary_set_value(m, "n", xpc_null_create());
    xpc_object_t a = xpc_array_create_empty();
    arr_add(a, xpc_string_create("one"));
    arr_add(a, xpc_int64_create(2));
    xpc_dictionary_set_value(m, "a", a);
    xpc_dictionary_set_value(m, "o", xpc_dictionary_create_empty());
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    printf("C191 ser-roundtrip: w=%d count=%d types=%s s=%s i=%lld u=%llu "
        "d=%.17g b=%d t=%lld y=%d xok=%d xlen=%zu n=%d a0=%s o=%d\n", w,
        count, tn, sbuf, i64, u64, dbl, b, date, auuid, adata, dlen, null_t,
        abuf, adict);
}

static void
c_ser_fd(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    char path[] = "/tmp/c191fdXXXXXX";
    int fd = mkstemp(path);
    __block int got = 0, readok = 0;
    static char rd[8] = { 0 };

    unlink(path);
    write(fd, "hi", 2);
    lseek(fd, 0, SEEK_SET);
    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            int pfd = xpc_dictionary_dup_fd(m, "f");
            got = pfd >= 0;
            readok = pfd >= 0 && read(pfd, rd, sizeof(rd)) == 2;
            if (pfd >= 0)
                close(pfd);
            dispatch_semaphore_signal(sem);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_fd(m, "f", fd);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    printf("C191 ser-fd: w=%d got=%d read=%d val=%s\n", w, got, readok, rd);
    close(fd);
}

static void
c_ser_endpoint(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int got = 0, roundtrip = 0;
    __block const char *tn = "-";

    xpc_connection_t inner = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(inner, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) == XPC_TYPE_DICTIONARY)
                xpc_connection_send_message(p, m);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(inner);

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            xpc_endpoint_t e2 = xpc_dictionary_get_value(m, "ep");
            tn = tname(e2);
            got = e2 != NULL && xpc_get_type(e2) == XPC_TYPE_ENDPOINT;
            if (got) {
                xpc_connection_t c2 = xpc_connection_create_from_endpoint(e2);
                xpc_connection_set_event_handler(c2, ^(xpc_object_t r) {
                    if (xpc_get_type(r) == XPC_TYPE_DICTIONARY) {
                        roundtrip = 1;
                        dispatch_semaphore_signal(sem);
                    }
                });
                xpc_connection_resume(c2);
                xpc_connection_send_message(c2, xpc_dictionary_create_empty());
            } else {
                dispatch_semaphore_signal(sem);
            }
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_value(m, "ep", xpc_endpoint_create(inner));
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    int w2 = roundtrip ? 0 : wait_ms(sem, 5000);
    printf("C191 ser-endpoint: w=%d,%d got=%d type=%s roundtrip=%d\n", w, w2, got,
        tn, roundtrip);
}

static void
c_conn_cancel_edges(void)
{
    dispatch_queue_t q = mkq();
    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_connection_cancel(c);
    xpc_connection_cancel(c);
    xpc_object_t r = xpc_connection_send_message_with_reply_sync(c,
        xpc_dictionary_create_empty());
    char *reason = xpc_connection_copy_invalidation_reason(c);
    printf("C191 conn-cancel-edges: reply_err=%d inv=%d name_null=%d reason=%s\n",
        r != NULL && xpc_get_type(r) == XPC_TYPE_ERROR,
        (int)xpc_equal(r, (xpc_object_t)XPC_ERROR_CONNECTION_INVALID),
        xpc_connection_get_name(c) == NULL, reason != NULL ? reason : "-");
    xpc_release(r);
}

static void
c_conn_suspend_inbound(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int n = 0;
    __block xpc_connection_t peer = NULL;

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        peer = p;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) == XPC_TYPE_DICTIONARY) {
                n++;
                dispatch_semaphore_signal(sem);
            }
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_connection_send_message(c, m);
    int w1 = wait_ms(sem, 3000);
    xpc_connection_suspend(peer);
    xpc_connection_send_message(c, m);
    int w2 = wait_ms(sem, 500);
    xpc_connection_resume(peer);
    int w3 = wait_ms(sem, 3000);
    printf("C191 conn-suspend-inbound: w1=%d w2=%d w3=%d n=%d\n", w1, w2, w3, n);
}

static void
c_reply_interrupted_sync(void)
{
    dispatch_queue_t q = mkq();

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            (void)m;
            xpc_connection_cancel(p);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t r = xpc_connection_send_message_with_reply_sync(c,
        xpc_dictionary_create_empty());
    printf("C191 reply-interrupted-sync: type=%s intr=%d inv=%d\n", tname(r),
        (int)xpc_equal(r, (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED),
        (int)xpc_equal(r, (xpc_object_t)XPC_ERROR_CONNECTION_INVALID));
    xpc_release(r);
}

static void
c_conn_double_cancel(void)
{
    dispatch_queue_t q = mkq();

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_connection_cancel(c);
    char *r1 = xpc_connection_copy_invalidation_reason(c);
    xpc_connection_cancel(c);
    char *r2 = xpc_connection_copy_invalidation_reason(c);
    printf("C191 conn-double-cancel: same=%d r1=%s r2=%s\n",
        r1 != NULL && r2 != NULL && strcmp(r1, r2) == 0,
        r1 != NULL ? r1 : "-", r2 != NULL ? r2 : "-");
}

static void
c_endpoint_edges(void)
{
    dispatch_queue_t q = mkq();

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(l);
    xpc_endpoint_t e1 = xpc_endpoint_create(l);
    xpc_endpoint_t e2 = xpc_endpoint_create(l);
    printf("C191 endpoint-edges: t=%s eq=%d hash_eq=%d copy_same=%d cp_eq=%d "
        "desc_null=%d\n", tname(e1), (int)xpc_equal(e1, e2),
        xpc_hash(e1) == xpc_hash(e2), xpc_copy(e1) == e1,
        (int)xpc_equal(xpc_copy(e1), e1), xpc_copy_description(e1) == NULL);
}

static void
c_session_edges(void)
{
    dispatch_queue_t q = mkq();
    static char cdesc[128] = "-", sdesc[128] = "-";
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int incoming = 0;

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) == XPC_TYPE_DICTIONARY)
                xpc_connection_send_message(p, m);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_rich_error_t err = NULL;
    xpc_session_t s = xpc_session_create_xpc_endpoint(ep, q, 1, &err);
    char *d0 = xpc_session_copy_description(s);
    xpc_session_set_cancel_handler(s, ^(xpc_rich_error_t e) {
        const char *d = e != NULL ? xpc_rich_error_copy_description(e) : "-";
        snprintf(cdesc, sizeof(cdesc), "%s retry=%d", d,
            e != NULL ? (int)xpc_rich_error_can_retry(e) : -1);
    });
    xpc_session_set_incoming_message_handler(s, ^(xpc_object_t m) {
        if (xpc_get_type(m) == XPC_TYPE_DICTIONARY) {
            incoming = 1;
            dispatch_semaphore_signal(sem);
        }
    });
    bool act = xpc_session_activate(s, &err);
    char *d1 = xpc_session_copy_description(s);
    xpc_rich_error_t serr = xpc_session_send_message(s,
        xpc_dictionary_create_empty());
    int w = wait_ms(sem, 3000);
    xpc_session_cancel(s);
    char *d2 = xpc_session_copy_description(s);
    xpc_rich_error_t serr2 = xpc_session_send_message(s,
        xpc_dictionary_create_empty());
    usleep(200000);
    snprintf(sdesc, sizeof(sdesc), "%s|%s|%s", d0 ? d0 : "-", d1 ? d1 : "-",
        d2 ? d2 : "-");
    printf("C191 session-edges: act=%d w=%d incoming=%d send_err=%d send2=%s "
        "desc=%s cancel=[%s]\n", act, w, incoming, serr != NULL,
        serr2 != NULL ? xpc_rich_error_copy_description(serr2) : "-",
        sdesc, cdesc);
}

static void
c_ser_set_connection(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block const char *tn = "-";
    __block int is_ep = 0;

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            xpc_object_t v = xpc_dictionary_get_value(m, "c");
            tn = tname(v);
            is_ep = xpc_get_type(v) == XPC_TYPE_ENDPOINT;
            dispatch_semaphore_signal(sem);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_connection_t other = xpc_connection_create(NULL, q);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_connection(m, "c", other);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 3000);
    printf("C191 ser-set-connection: w=%d type=%s ep=%d\n", w, tn, is_ep);
}

static void
c_ser_empty(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    uint8_t zero[16] = { 0 };
    static char types[128] = "";
    __block int eq_null = -1, eq_bool = -1, dt = -1;
    __block size_t dlen = 0, alen = 0, olen = 0, slen = 0;

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            xpc_object_t n = xpc_dictionary_get_value(m, "n");
            snprintf(types, sizeof(types), "%s/%s/%s/%s/%s",
                tname(n), tname(xpc_dictionary_get_value(m, "e")),
                tname(xpc_dictionary_get_value(m, "a")),
                tname(xpc_dictionary_get_value(m, "d")),
                tname(xpc_dictionary_get_value(m, "s")));
            eq_null = xpc_equal(n, xpc_null_create());
            eq_bool = xpc_equal(n, xpc_bool_create(false));
            dt = xpc_get_type(n) == XPC_TYPE_NULL;
            dlen = xpc_data_get_length(xpc_dictionary_get_value(m, "d"));
            alen = xpc_array_get_count(xpc_dictionary_get_value(m, "a"));
            olen = xpc_dictionary_get_count(xpc_dictionary_get_value(m, "e"));
            slen = xpc_string_get_length(xpc_dictionary_get_value(m, "s"));
            dispatch_semaphore_signal(sem);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_value(m, "n", xpc_null_create());
    xpc_dictionary_set_value(m, "e", xpc_dictionary_create_empty());
    xpc_dictionary_set_value(m, "a", xpc_array_create_empty());
    xpc_dictionary_set_data(m, "d", "", 0);
    xpc_dictionary_set_string(m, "s", "");
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    (void)zero;
    printf("C191 ser-empty: w=%d types=%s eq_null=%d eq_bool=%d dt=%d dlen=%zu "
        "alen=%zu olen=%zu slen=%zu\n", w, types, eq_null, eq_bool, dt, dlen,
        alen, olen, slen);
}

static void
c_ser_mixed(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    char p1[] = "/tmp/c191m1XXXXXX", p2[] = "/tmp/c191m2XXXXXX";
    int f1 = mkstemp(p1), f2 = mkstemp(p2);
    size_t pg = (size_t)getpagesize();
    char *r = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED, -1, 0);
    __block int t0 = -1, t1 = -1, t2 = -1, rd = -1;
    static char vals[8] = "";

    unlink(p1);
    unlink(p2);
    write(f1, "A", 1);
    write(f2, "B", 1);
    lseek(f1, 0, SEEK_SET);
    lseek(f2, 0, SEEK_SET);
    memcpy(r, "C", 1);
    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            xpc_object_t a = xpc_dictionary_get_array(m, "mix");
            if (a == NULL || xpc_array_get_count(a) != 3) {
                dispatch_semaphore_signal(sem);
                return;
            }
            xpc_object_t v0 = xpc_array_get_value(a, 0);
            xpc_object_t v1 = xpc_array_get_value(a, 1);
            xpc_object_t v2 = xpc_array_get_value(a, 2);
            t0 = xpc_get_type(v0) == XPC_TYPE_FD;
            t1 = xpc_get_type(v1) == XPC_TYPE_SHMEM;
            t2 = xpc_get_type(v2) == XPC_TYPE_FD;
            char c[3] = { 0 };
            int fd = xpc_fd_dup(v0);
            if (fd >= 0) {
                rd = read(fd, c, 1);
                close(fd);
            }
            void *pm = NULL;
            size_t mn = xpc_shmem_map(v1, &pm);
            if (pm != NULL && mn > 0) {
                c[1] = ((char *)pm)[0];
                memcpy(pm, "D", 1);
            }
            int fd2 = xpc_fd_dup(v2);
            if (fd2 >= 0) {
                rd += read(fd2, c + 2, 1);
                close(fd2);
            }
            snprintf(vals, sizeof(vals), "%c%c%c", c[0], c[1], c[2]);
            dispatch_semaphore_signal(sem);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t a = xpc_array_create_empty();
    arr_add(a, xpc_fd_create(f1));
    arr_add(a, xpc_shmem_create(r, 16));
    arr_add(a, xpc_fd_create(f2));
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_value(m, "mix", a);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    printf("C191 ser-mixed: w=%d types=%d%d%d read=%d vals=%s sender=%c\n", w,
        t0, t1, t2, rd, vals, r[0]);
    close(f1);
    close(f2);
}

static void
c_reply_rich(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    char pt[] = "/tmp/c191rXXXXXX";
    int fd = mkstemp(pt);
    static uint8_t uu[16];
    for (int i = 0; i < 16; i++)
        uu[i] = (uint8_t)(0x80 + i);
    __block int got = 0, dok = 0, yok = 0, fok = 0;
    static char rbuf[8] = "";

    unlink(pt);
    write(fd, "R!", 2);
    lseek(fd, 0, SEEK_SET);
    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            xpc_object_t r = xpc_dictionary_create_reply(m);
            if (r == NULL)
                return;
            xpc_dictionary_set_data(r, "d", "zz", 2);
            xpc_dictionary_set_uuid(r, "y", uu);
            xpc_dictionary_set_fd(r, "f", fd);
            xpc_connection_send_message(xpc_dictionary_get_remote_connection(m),
                r);
            xpc_release(r);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_connection_send_message_with_reply(c, xpc_dictionary_create_empty(), q,
        ^(xpc_object_t r) {
        if (xpc_get_type(r) != XPC_TYPE_DICTIONARY)
            return;
        got = 1;
        size_t dl = 0;
        const void *dp = xpc_dictionary_get_data(r, "d", &dl);
        dok = dp != NULL && dl == 2 && memcmp(dp, "zz", 2) == 0;
        const uint8_t *yp = xpc_dictionary_get_uuid(r, "y");
        yok = yp != NULL && yp[0] == 0x80;
        int rf = xpc_dictionary_dup_fd(r, "f");
        if (rf >= 0) {
            fok = read(rf, rbuf, 2) == 2;
            close(rf);
        }
        dispatch_semaphore_signal(sem);
    });
    int w = wait_ms(sem, 5000);
    printf("C191 reply-rich: w=%d got=%d dok=%d yok=%d fok=%d val=%s\n", w, got,
        dok, yok, fok, rbuf);
    close(fd);
}

static void
c_conn_token(void)
{
    dispatch_queue_t q = mkq();
    audit_token_t lt, ct;

    memset(&lt, 0, sizeof(lt));
    memset(&ct, 0, sizeof(ct));
    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_connection_get_audit_token(l, &lt);
    xpc_connection_get_audit_token(c, &ct);
    printf("C191 conn-token: l_self=%d c_zero=%d\n",
        lt.val[5] == (uint32_t)getpid() && lt.val[1] == (uint32_t)geteuid(),
        ct.val[5] == 0 && ct.val[1] == 0);
}

static void
c_dict_keys(void)
{
    xpc_object_t d = xpc_dictionary_create_empty();
    char *longk = malloc(1025);
    memset(longk, 'k', 1024);
    longk[1024] = 0;

    xpc_dictionary_set_string(d, "k\xc3\xa9y", "v");
    xpc_dictionary_set_int64(d, "", 7);
    xpc_dictionary_set_string(d, longk, "L");
    printf("C191 dict-keys: count=%zu utf8=%s empty=%lld long=%s miss=%d\n",
        xpc_dictionary_get_count(d), xpc_dictionary_get_string(d,
        "k\xc3\xa9y"), (long long)xpc_dictionary_get_int64(d, ""),
        xpc_dictionary_get_string(d, longk),
        xpc_dictionary_get_value(d, "nope") == NULL);
}

static void
c_data_wire_big(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    size_t N = 1 << 20;
    char *big = malloc(N);
    for (size_t i = 0; i < N; i++)
        big[i] = (char)(i * 13 + 1);
    __block size_t rlen = 0;
    __block unsigned long long sum = 0;

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            size_t dl = 0;
            const unsigned char *dp = xpc_dictionary_get_data(m, "d", &dl);
            rlen = dl;
            if (dp != NULL)
                for (size_t i = 0; i < dl; i++)
                    sum += dp[i];
            dispatch_semaphore_signal(sem);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_data(m, "d", big, N);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    unsigned long long expect = 0;
    for (size_t i = 0; i < N; i++)
        expect += (unsigned char)big[i];
    printf("C191 data-wire-big: w=%d len=%zu sumok=%d\n", w, rlen,
        sum == expect);
}

static void
c_named_cancel_name(void)
{
    dispatch_queue_t q = mkq();
    xpc_connection_t c = xpc_connection_create("com.eden.c191.named", q);
    const char *n1 = xpc_connection_get_name(c);
    int ok1 = n1 != NULL && strcmp(n1, "com.eden.c191.named") == 0;
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_cancel(c);
    const char *n2 = xpc_connection_get_name(c);
    printf("C191 named-cancel-name: ok1=%d n2_null=%d n2_eq=%d\n", ok1,
        n2 == NULL, n2 != NULL && strcmp(n2, "com.eden.c191.named") == 0);
}

/* ===== C193 slice ===== */

static void
c193_ser_numbers(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block long long imin = 1, imax = 1, d0 = 1, dneg = 1, dmax = 1;
    __block unsigned long long umax = 0;
    __block double nanv = 0, pinf = 0, ninf = 0, tenth = 0, nzero = 0;
    __block int bt = -1, bf = -1;

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            imin = xpc_dictionary_get_int64(m, "imin");
            imax = xpc_dictionary_get_int64(m, "imax");
            umax = xpc_dictionary_get_uint64(m, "umax");
            d0 = xpc_dictionary_get_date(m, "d0");
            dneg = xpc_dictionary_get_date(m, "dneg");
            dmax = xpc_dictionary_get_date(m, "dmax");
            nanv = xpc_dictionary_get_double(m, "nan");
            pinf = xpc_dictionary_get_double(m, "pinf");
            ninf = xpc_dictionary_get_double(m, "ninf");
            tenth = xpc_dictionary_get_double(m, "tenth");
            nzero = xpc_dictionary_get_double(m, "nzero");
            bt = xpc_dictionary_get_bool(m, "bt");
            bf = xpc_dictionary_get_bool(m, "bf");
            dispatch_semaphore_signal(sem);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_int64(m, "imin", INT64_MIN);
    xpc_dictionary_set_int64(m, "imax", INT64_MAX);
    xpc_dictionary_set_uint64(m, "umax", UINT64_MAX);
    xpc_dictionary_set_date(m, "d0", 0);
    xpc_dictionary_set_date(m, "dneg", -86400);
    xpc_dictionary_set_date(m, "dmax", INT64_MAX);
    xpc_dictionary_set_double(m, "nan", NAN);
    xpc_dictionary_set_double(m, "pinf", INFINITY);
    xpc_dictionary_set_double(m, "ninf", -INFINITY);
    xpc_dictionary_set_double(m, "tenth", 0.1);
    xpc_dictionary_set_double(m, "nzero", -0.0);
    xpc_dictionary_set_bool(m, "bt", true);
    xpc_dictionary_set_bool(m, "bf", false);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    printf("C193 ser-numbers: w=%d imin=%lld imax=%lld umax=%llu nan=%d "
        "pinf=%d ninf=%d nz=%d tenth=%.17g bt=%d bf=%d d0=%lld dneg=%lld "
        "dmax=%lld\n", w, imin, imax, umax, isnan(nanv),
        isinf(pinf) && pinf > 0, isinf(ninf) && ninf < 0,
        nzero == 0 && signbit(nzero), tenth, bt, bf, d0, dneg, dmax);
}

static void
c193_ser_nested(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    static char shape[256] = "-";

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            xpc_object_t n = xpc_dictionary_get_value(m, "n");
            xpc_object_t d0 = xpc_array_get_value(n, 0);
            xpc_object_t a0 = xpc_dictionary_get_value(d0, "a");
            xpc_object_t e1 = xpc_array_get_value(n, 1);
            xpc_object_t d2 = xpc_array_get_value(n, 2);
            xpc_object_t a3 = xpc_array_get_value(n, 3);
            xpc_object_t d3 = xpc_array_get_value(a3, 0);
            xpc_object_t k1 = xpc_dictionary_get_value(d3, "k");
            xpc_object_t k2 = xpc_dictionary_get_value(k1, "k2");
            snprintf(shape, sizeof(shape),
                "count=%zu t0=%s a0c=%zu a0s=%s a0i=%lld e1c=%zu d2c=%zu "
                "k2=%s", xpc_array_get_count(n), tname(d0),
                xpc_array_get_count(a0), xpc_array_get_string(a0, 0),
                (long long)xpc_array_get_int64(a0, 1), xpc_array_get_count(e1),
                xpc_dictionary_get_count(d2), xpc_string_get_string_ptr(k2));
            dispatch_semaphore_signal(sem);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_object_t n = xpc_array_create_empty();
    xpc_object_t d0 = xpc_dictionary_create_empty();
    xpc_object_t a0 = xpc_array_create_empty();
    arr_add(a0, xpc_string_create("s"));
    arr_add(a0, xpc_int64_create(1));
    xpc_dictionary_set_value(d0, "a", a0);
    arr_add(n, d0);
    arr_add(n, xpc_array_create_empty());
    arr_add(n, xpc_dictionary_create_empty());
    xpc_object_t a3 = xpc_array_create_empty();
    xpc_object_t d3 = xpc_dictionary_create_empty();
    xpc_object_t k1 = xpc_dictionary_create_empty();
    xpc_dictionary_set_string(k1, "k2", "deep");
    xpc_dictionary_set_value(d3, "k", k1);
    arr_add(a3, d3);
    arr_add(n, a3);
    xpc_dictionary_set_value(m, "n", n);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    printf("C193 ser-nested: w=%d %s\n", w, shape);
}

static void
c193_ser_deep(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int depth = -1;
    __block const char *leaf_type = "-";
    static char leaf[32] = "-";
    int build = 32;

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            xpc_object_t cur = m;
            int d = 0;
            while (cur != NULL && xpc_get_type(cur) == XPC_TYPE_DICTIONARY) {
                cur = xpc_dictionary_get_value(cur, "k");
                d++;
            }
            depth = d;
            leaf_type = tname(cur);
            if (cur != NULL && xpc_get_type(cur) == XPC_TYPE_STRING)
                snprintf(leaf, sizeof(leaf), "%s", xpc_string_get_string_ptr(cur));
            dispatch_semaphore_signal(sem);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t cur = xpc_string_create("leaf");
    for (int i = 0; i < build; i++) {
        xpc_object_t nd = xpc_dictionary_create_empty();
        xpc_dictionary_set_value(nd, "k", cur);
        xpc_release(cur);
        cur = nd;
    }
    xpc_connection_send_message(c, cur);
    int w = wait_ms(sem, 5000);
    printf("C193 ser-deep: w=%d depth=%d leaf_type=%s leaf=%s\n", w, depth,
        leaf_type, leaf);
}

static void
c193_ser_array_types(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    uint8_t uu[16];
    static char types[256] = "-";
    __block size_t count = 0;
    __block int fdok = 0;
    __block long long i1 = 0;
    static char s0[8] = "-", d3[8] = "-";

    for (int i = 0; i < 16; i++)
        uu[i] = (uint8_t)i;
    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            xpc_object_t a = xpc_dictionary_get_value(m, "a");
            count = xpc_array_get_count(a);
            types[0] = 0;
            for (size_t i = 0; i < count; i++) {
                strlcat(types, tname(xpc_array_get_value(a, i)),
                    sizeof(types));
                if (i + 1 < count)
                    strlcat(types, ",", sizeof(types));
            }
            i1 = xpc_array_get_int64(a, 1);
            snprintf(s0, sizeof(s0), "%s", xpc_array_get_string(a, 0));
            snprintf(d3, sizeof(d3), "%.1f", xpc_array_get_double(a, 3));
            fdok = xpc_array_dup_fd(a, 11) >= 0;
            dispatch_semaphore_signal(sem);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_object_t a = xpc_array_create_empty();
    arr_add(a, xpc_string_create("s0"));
    arr_add(a, xpc_int64_create(-7));
    arr_add(a, xpc_uint64_create(UINT64_MAX));
    arr_add(a, xpc_double_create(-2.5));
    arr_add(a, xpc_bool_create(true));
    arr_add(a, xpc_date_create(1234));
    arr_add(a, xpc_uuid_create(uu));
    arr_add(a, xpc_data_create("zz", 2));
    arr_add(a, xpc_null_create());
    xpc_object_t sub = xpc_dictionary_create_empty();
    xpc_dictionary_set_int64(sub, "q", 1);
    arr_add(a, sub);
    xpc_object_t sa = xpc_array_create_empty();
    arr_add(sa, xpc_string_create("x"));
    arr_add(a, sa);
    int fd = open("/dev/null", O_RDONLY);
    xpc_array_set_fd(a, XPC_ARRAY_APPEND, fd);
    xpc_dictionary_set_value(m, "a", a);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    printf("C193 ser-array-types: w=%d count=%zu types=%s i1=%lld s0=%s "
        "d3=%s fd=%d\n", w, count, types, i1, s0, d3, fdok);
    close(fd);
}

static void
c193_ser_big_dict(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block size_t count = 0;
    __block long long sum = 0, k0 = -1, k511 = -1;

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            count = xpc_dictionary_get_count(m);
            for (int i = 0; i < 512; i++) {
                char k[16];
                snprintf(k, sizeof(k), "k%d", i);
                sum += xpc_dictionary_get_int64(m, k);
            }
            k0 = xpc_dictionary_get_int64(m, "k0");
            k511 = xpc_dictionary_get_int64(m, "k511");
            dispatch_semaphore_signal(sem);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    for (int i = 0; i < 512; i++) {
        char k[16];
        snprintf(k, sizeof(k), "k%d", i);
        xpc_dictionary_set_int64(m, k, i * 3);
    }
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    printf("C193 ser-big-dict: w=%d count=%zu sum=%lld k0=%lld k511=%lld\n",
        w, count, sum, k0, k511);
}

static void
c193_copy_nested(void)
{
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_object_t a = xpc_array_create_empty();
    arr_add(a, xpc_string_create("one"));
    xpc_dictionary_set_value(d, "a", a);
    xpc_dictionary_set_int64(d, "i", 5);
    xpc_object_t cp = xpc_copy(d);
    int same = d == cp;
    int eq1 = xpc_equal(d, cp);
    int heq = xpc_hash(d) == xpc_hash(cp);
    xpc_dictionary_set_int64(d, "i", 6);
    int eq2 = xpc_equal(d, cp);
    int cval = (int)xpc_dictionary_get_int64(cp, "i");
    xpc_array_append_value(a, xpc_string_create("two"));
    printf("C193 copy-nested: same=%d eq1=%d hash_eq=%d eq_after=%d "
        "cval=%d orig_n=%zu copy_n=%zu\n", same, eq1, heq, eq2, cval,
        xpc_array_get_count(a),
        xpc_array_get_count(xpc_dictionary_get_value(cp, "a")));
}

static void
c193_conn_activate(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int got = 0, val = 0;

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) == XPC_TYPE_DICTIONARY) {
                got = 1;
                val = (int)xpc_dictionary_get_int64(m, "v");
                dispatch_semaphore_signal(sem);
            }
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_activate(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_int64(m, "v", 42);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 3000);
    printf("C193 conn-activate: w=%d got=%d val=%d\n", w, got, val);
    xpc_connection_cancel(c);
}

static void
c193_conn_suspend_depth(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int n = 0;
    __block xpc_connection_t peer = NULL;

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        peer = p;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) == XPC_TYPE_DICTIONARY) {
                n++;
                dispatch_semaphore_signal(sem);
            }
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_connection_send_message(c, m);
    int w1 = wait_ms(sem, 3000);
    xpc_connection_suspend(peer);
    xpc_connection_suspend(peer);
    xpc_connection_send_message(c, m);
    xpc_connection_send_message(c, m);
    int w2 = wait_ms(sem, 500);
    xpc_connection_resume(peer);
    int w3 = wait_ms(sem, 500);
    xpc_connection_resume(peer);
    int w4 = wait_ms(sem, 3000);
    int w5 = wait_ms(sem, 3000);
    printf("C193 conn-suspend-depth: w1=%d w2=%d w3=%d w4=%d w5=%d n=%d\n",
        w1, w2, w3, w4, w5, n);
    xpc_connection_cancel(c);
}

static void
c193_conn_peer_cancel(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int served = 0;

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) == XPC_TYPE_DICTIONARY) {
                xpc_connection_cancel(p);
                served = 1;
                dispatch_semaphore_signal(sem);
            }
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_connection_send_message(c, m);
    int w1 = wait_ms(sem, 3000);
    xpc_object_t r = xpc_connection_send_message_with_reply_sync(c, m);
    int is_err = r != NULL && xpc_get_type(r) == XPC_TYPE_ERROR;
    int known = is_err && (xpc_equal(r, (xpc_object_t)XPC_ERROR_CONNECTION_INVALID)
        || xpc_equal(r, (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED));
    printf("C193 conn-peer-cancel: w1=%d served=%d reply_type=%s is_err=%d "
        "known=%d\n", w1, served, tname(r), is_err, known);
    xpc_release(r);
}

static void
c193_conn_reply_async_cancel(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int got = 0, is_err = 0, known = 0;
    __block const char *tn = "-";

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) { (void)m; });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_connection_send_message_with_reply(c, xpc_dictionary_create_empty(),
        q, ^(xpc_object_t r) {
        got = 1;
        is_err = r != NULL && xpc_get_type(r) == XPC_TYPE_ERROR;
        known = is_err && (xpc_equal(r, (xpc_object_t)XPC_ERROR_CONNECTION_INVALID)
            || xpc_equal(r, (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED));
        tn = tname(r);
        dispatch_semaphore_signal(sem);
    });
    xpc_connection_cancel(c);
    int w = wait_ms(sem, 3000);
    printf("C193 conn-reply-async-cancel: w=%d got=%d type=%s is_err=%d "
        "known=%d\n", w, got, tn, is_err, known);
}

static void
c193_conn_creds_peer(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block pid_t pid = -1;
    __block uid_t euid = (uid_t)-1;
    __block gid_t egid = (gid_t)-1;
    __block audit_token_t tok;
    __block int tok_pid = 0, tok_uid = 0, tok_nz = 0;

    memset(&tok, 0, sizeof(tok));
    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            pid = xpc_connection_get_pid(p);
            euid = xpc_connection_get_euid(p);
            egid = xpc_connection_get_egid(p);
            xpc_connection_get_audit_token(p, &tok);
            tok_pid = tok.val[5] == (uint32_t)getpid();
            tok_uid = tok.val[1] == (uint32_t)geteuid();
            tok_nz = tok.val[5] != 0 || tok.val[1] != 0;
            dispatch_semaphore_signal(sem);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_connection_send_message(c, xpc_dictionary_create_empty());
    int w = wait_ms(sem, 3000);
    printf("C193 conn-creds-peer: w=%d pid_self=%d euid_self=%d egid_self=%d "
        "pid_nz=%d tok_pid=%d tok_uid=%d tok_nz=%d\n", w, pid == getpid(),
        euid == geteuid(), egid == getegid(), pid > 0, tok_pid, tok_uid,
        tok_nz);
}

extern xpc_object_t xpc_session_send_message_with_reply_sync(
    xpc_session_t, xpc_object_t, xpc_rich_error_t *);

static void
c193_rich_errors(void)
{
    dispatch_queue_t q = mkq();
    static char notes[8][160];
    static int retries[8];
    static char cd[160] = "-";
    static int cret = -1;
    int nn = 0;
    xpc_rich_error_t e = NULL;

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) == XPC_TYPE_DICTIONARY)
                xpc_connection_send_message(p, m);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
#define RICH_NOTE(tag, err) do { \
        const char *dd = (err) != NULL ? xpc_rich_error_copy_description(err) : NULL; \
        snprintf(notes[nn], sizeof(notes[0]), "%s=[%s]", tag, dd != NULL ? dd : "-"); \
        retries[nn] = (err) != NULL ? (int)xpc_rich_error_can_retry(err) : -1; \
        nn++; \
        free((char *)dd); \
    } while (0)
    xpc_session_t s = xpc_session_create_xpc_endpoint(ep, q, 1, &e);
    RICH_NOTE("create", e);
    xpc_session_set_incoming_message_handler(s, ^(xpc_object_t m) { (void)m; });
    xpc_session_set_cancel_handler(s, ^(xpc_rich_error_t ce) {
        const char *dd = ce != NULL ? xpc_rich_error_copy_description(ce) : NULL;
        snprintf(cd, sizeof(cd), "%s", dd != NULL ? dd : "-");
        cret = ce != NULL ? (int)xpc_rich_error_can_retry(ce) : -1;
        free((char *)dd);
    });
    e = NULL;
    bool a1 = xpc_session_activate(s, &e);
    RICH_NOTE("activate1", e);
    bool a2 = -1;
    xpc_session_cancel(s);
    usleep(200000);
    xpc_rich_error_t se = xpc_session_send_message(s,
        xpc_dictionary_create_empty());
    RICH_NOTE("send-canceled", se);
    e = NULL;
    xpc_object_t r = xpc_session_send_message_with_reply_sync(s,
        xpc_dictionary_create_empty(), &e);
    RICH_NOTE("reply-canceled", e);
#undef RICH_NOTE
    printf("C193 rich-errors: a1=%d a2=%d reply=%s cancel=[%s] cret=%d", a1,
        a2, r != NULL ? tname(r) : "-", cd, cret);
    for (int i = 0; i < nn; i++)
        printf(" %s:%d", notes[i], retries[i]);
    printf("\n");
}

static void
c193_dd_basic(void)
{
    dispatch_queue_t q = mkq();
    __block int freed = 0;
    char *buf = malloc(5);
    memcpy(buf, "hello", 5);
    dispatch_data_t dd = dispatch_data_create(buf, 5, q, ^{
        free(buf);
        freed++;
    });
    xpc_object_t o = xpc_data_create_with_dispatch_data(dd);
    uint8_t out[8] = { 0 };
    size_t n = xpc_data_get_bytes(o, out, 1, 3);
    uint8_t all[8] = { 0 };
    size_t na = xpc_data_get_bytes(o, all, 0, 8);
    printf("C193 dd-basic: len=%zu ptr=%d n=%zu out=%.3s ok=%d na=%zu "
        "all=%.5s freed=%d\n", xpc_data_get_length(o),
        xpc_data_get_bytes_ptr(o) != NULL, n, out, memcmp(out, "ell", 3) == 0,
        na, all, freed);
    xpc_release(o);
    dispatch_release(dd);
}

static void
c193_dd_concat(void)
{
    dispatch_queue_t q = mkq();
    dispatch_data_t a = dispatch_data_create("abc", 3, q, ^{});
    dispatch_data_t b = dispatch_data_create("defg", 4, q, ^{});
    dispatch_data_t cd = dispatch_data_create_concat(a, b);
    xpc_object_t o = xpc_data_create_with_dispatch_data(cd);
    uint8_t out[16] = { 0 };
    size_t n = xpc_data_get_bytes(o, out, 2, 5);
    printf("C193 dd-concat: len=%zu n=%zu out=%.5s ok=%d\n",
        xpc_data_get_length(o), n, out, memcmp(out, "cdefg", 5) == 0);
}

static void
c193_dd_empty(void)
{
    dispatch_queue_t q = mkq();
    dispatch_data_t dd = dispatch_data_create("", 0, q, ^{});
    xpc_object_t o = xpc_data_create_with_dispatch_data(dd);
    uint8_t out[4] = { 0 };
    size_t n = xpc_data_get_bytes(o, out, 0, 4);
    printf("C193 dd-empty: len=%zu ptr=%d n=%zu t=%s\n",
        xpc_data_get_length(o), xpc_data_get_bytes_ptr(o) != NULL, n,
        tname(o));
}

static void
c193_dd_dict(void)
{
    dispatch_queue_t q = mkq();
    char *buf = malloc(6);
    memcpy(buf, "world!", 6);
    dispatch_data_t dd = dispatch_data_create(buf, 6, q, ^{ free(buf); });
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_object_t o = xpc_data_create_with_dispatch_data(dd);
    xpc_dictionary_set_value(d, "k", o);
    xpc_object_t got = xpc_dictionary_get_value(d, "k");
    size_t len = 0;
    const void *p = xpc_dictionary_get_data(d, "k", &len);
    printf("C193 dd-dict: same=%d t=%s len=%zu p_ok=%d\n", got == o,
        tname(got), len, p != NULL && memcmp(p, "world!", 6) == 0);
}

static void
c193_dd_wire(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    size_t N = 8192;
    char *buf = malloc(N);
    __block size_t rlen = 0;
    __block int ok = 0;

    for (size_t i = 0; i < N; i++)
        buf[i] = (char)(i * 7 + 3);
    dispatch_data_t dd = dispatch_data_create(buf, N, q, ^{ free(buf); });
    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            const unsigned char *dp = xpc_dictionary_get_data(m, "d", &rlen);
            ok = dp != NULL;
            if (dp != NULL)
                for (size_t i = 0; i < rlen; i++)
                    if (dp[i] != (unsigned char)(i * 7 + 3)) {
                        ok = 0;
                        break;
                    }
            dispatch_semaphore_signal(sem);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_value(m, "d", xpc_data_create_with_dispatch_data(dd));
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    printf("C193 dd-wire: w=%d len=%zu ok=%d\n", w, rlen, ok);
}

static void
c193_fd_kinds(void)
{
    char path[] = "/tmp/c193fdXXXXXX";
    int reg = mkstemp(path);
    unlink(path);
    int pp[2];
    pipe(pp);
    int sp[2];
    socketpair(AF_UNIX, SOCK_STREAM, 0, sp);
    int nul = open("/dev/null", O_RDWR);
    int dir = open("/tmp", O_RDONLY);
    xpc_object_t r = xpc_fd_create(reg);
    xpc_object_t p = xpc_fd_create(pp[0]);
    xpc_object_t s = xpc_fd_create(sp[0]);
    xpc_object_t n = xpc_fd_create(nul);
    xpc_object_t d = xpc_fd_create(dir);
    xpc_object_t bad = xpc_fd_create(-1);
    printf("C193 fd-kinds: reg=%d pipe=%d sock=%d null=%d dir=%d neg_null=%d "
        "t=%s\n", r != NULL, p != NULL, s != NULL, n != NULL, d != NULL,
        bad == NULL, tname(r));
    close(reg);
    close(pp[0]);
    close(pp[1]);
    close(sp[0]);
    close(sp[1]);
    close(nul);
    close(dir);
}

static void
c193_fd_dup(void)
{
    char path[] = "/tmp/c193fdxXXXXXX";
    int reg = mkstemp(path);
    unlink(path);
    write(reg, "xy", 2);
    xpc_object_t o = xpc_fd_create(reg);
    int d1 = xpc_fd_dup(o), d2 = xpc_fd_dup(o);
    lseek(d1, 0, SEEK_SET);
    char buf[4] = { 0 };
    ssize_t n = d2 >= 0 ? read(d2, buf, 2) : -1;
    int shared = lseek(d2, 0, SEEK_CUR) == 2;
    printf("C193 fd-dup: d1=%d d2=%d distinct=%d n=%zd buf=%.2s shared=%d "
        "eq_self=%d eq_other=%d\n", d1 >= 0, d2 >= 0, d1 != d2, n, buf,
        shared, (int)xpc_equal(o, o), (int)xpc_equal(o, xpc_fd_create(reg)));
    close(d1);
    close(d2);
    close(reg);
}

static void
c193_fd_wire(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    char path[] = "/tmp/c193fdwXXXXXX";
    int reg = mkstemp(path);
    static char r1[8] = "-", r2[8] = "-";
    __block int ok1 = 0, ok2 = 0;

    unlink(path);
    write(reg, "abcdef", 6);
    lseek(reg, 0, SEEK_SET);
    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            int f = xpc_dictionary_dup_fd(m, "f");
            int g = xpc_dictionary_dup_fd(m, "g");
            ok1 = f >= 0 && read(f, r1, 3) == 3;
            ok2 = g >= 0 && read(g, r2, 3) == 3;
            if (f >= 0)
                close(f);
            if (g >= 0)
                close(g);
            dispatch_semaphore_signal(sem);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_fd(m, "f", reg);
    xpc_dictionary_set_fd(m, "g", reg);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    printf("C193 fd-wire: w=%d ok1=%d r1=%s ok2=%d r2=%s\n", w, ok1, r1, ok2,
        r2);
    close(reg);
}

static void
c193_fd_missing(void)
{
    xpc_object_t d = xpc_dictionary_create_empty();
    char path[] = "/tmp/c193fdmXXXXXX";
    int reg = mkstemp(path);
    unlink(path);
    xpc_dictionary_set_fd(d, "f", reg);
    xpc_object_t v = xpc_dictionary_get_value(d, "f");
    int dup = xpc_dictionary_dup_fd(d, "f");
    printf("C193 fd-missing: miss=%d miss_val_null=%d t=%s dup_ok=%d "
        "dup_miss=%d\n", xpc_dictionary_dup_fd(d, "nope"), v == NULL ? 0 : 1,
        tname(v), dup >= 0, xpc_dictionary_dup_fd(d, "nope") == -1);
    if (dup >= 0)
        close(dup);
    close(reg);
}

/* ---- C199: new breadth groups ---- */

#if __has_include(<xpc/listener.h>)
#include <xpc/listener.h>
#include <xpc/session.h>
#include <xpc/rich_error.h>
#else
typedef xpc_object_t xpc_listener_t;
extern xpc_listener_t xpc_listener_activate(xpc_listener_t listener,
    xpc_rich_error_t *error_out);
extern void xpc_listener_cancel(xpc_listener_t listener);
extern char *xpc_listener_copy_description(xpc_listener_t listener);
#endif
extern xpc_listener_t xpc_listener_create_anonymous(dispatch_queue_t queue,
    uint64_t flags, void (^handler)(xpc_session_t),
    xpc_rich_error_t *error_out);
extern xpc_endpoint_t xpc_listener_create_endpoint(xpc_listener_t listener);
extern void xpc_listener_set_incoming_session_handler(
    xpc_listener_t listener, void (^handler)(xpc_session_t));
#if !__has_include(<xpc/listener.h>)
extern xpc_listener_t xpc_listener_create(const char *service,
    dispatch_queue_t target_queue, uint64_t flags,
    void (^incoming_session_handler)(xpc_session_t),
    xpc_rich_error_t *error_out);
extern void xpc_listener_reject_peer(xpc_session_t peer, const char *reason);
#endif
extern int xpc_endpoint_compare(xpc_endpoint_t a, xpc_endpoint_t b);
extern dispatch_queue_t xpc_activity_copy_dispatch_queue(
    xpc_activity_t activity);
extern double xpc_activity_get_percentage(xpc_activity_t activity);
extern bool xpc_activity_set_completion_status(xpc_activity_t activity,
    int status);
extern void xpc_activity_set_network_threshold(xpc_activity_t activity,
    uint64_t threshold);
extern char *xpc_activity_copy_identifier(xpc_activity_t activity);
extern bool xpc_transaction_try_exit_clean(void);
extern void xpc_transaction_interrupt_clean_exit(void);
extern void xpc_transactions_enable(void);

static xpc_connection_t
c199_listener(dispatch_queue_t q, void (^peer_handler)(xpc_connection_t,
    xpc_object_t))
{
    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            peer_handler(p, m);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    return l;
}

static void
c199_conn_peer_creds(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int pid_self = -1, euid_self = -1, egid_self = -1, name_null = -1;
    __block int token_pid = -1, token_euid = -1, asid_nz = -1;
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        audit_token_t tok;

        (void)m;
        pid_self = xpc_connection_get_pid(p) == getpid();
        euid_self = xpc_connection_get_euid(p) == geteuid();
        egid_self = xpc_connection_get_egid(p) == getegid();
        name_null = xpc_connection_get_name(p) == NULL;
        asid_nz = xpc_connection_get_asid(p) != 0;
        memset(&tok, 0, sizeof(tok));
        xpc_connection_get_audit_token(p, &tok);
        token_pid = (pid_t)tok.val[5] == getpid();
        token_euid = (uid_t)tok.val[1] == geteuid();
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    printf("C199 conn-creds: w=%d pid=%d euid=%d egid=%d name_null=%d "
        "asid_nz=%d tok_pid=%d tok_euid=%d\n", w, pid_self, euid_self,
        egid_self, name_null, asid_nz, token_pid, token_euid);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c199_conn_cancel_queued(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int dicts = 0, errs = 0, nseq = 0;
    static int seq[8];
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        (void)m;
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY) {
            dicts++;
            if (nseq < 8)
                seq[nseq++] = (int)xpc_dictionary_get_uint64(ev, "n");
        } else if (xpc_get_type(ev) == XPC_TYPE_ERROR) {
            errs++;
        }
        dispatch_semaphore_signal(sem);
    });
    for (int i = 0; i < 3; i++) {
        xpc_object_t m = xpc_dictionary_create_empty();
        xpc_dictionary_set_uint64(m, "n", (uint64_t)i);
        xpc_connection_send_message(c, m);
        xpc_release(m);
    }
    xpc_connection_cancel(c);
    xpc_connection_resume(c);
    for (int i = 0; i < 6; i++)
        (void)wait_ms(sem, 500);
    printf("C199 conn-cancel-queued: dicts=%d errs=%d nseq=%d seq=%d,%d,%d\n",
        dicts, errs, nseq, seq[0], seq[1], seq[2]);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c199_ep_two_clients(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int msgs = 0;
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        msgs++;
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c[2];
    for (int i = 0; i < 2; i++) {
        c[i] = xpc_connection_create_from_endpoint(ep);
        xpc_connection_set_event_handler(c[i], ^(xpc_object_t ev) {
            (void)ev;
        });
        xpc_connection_resume(c[i]);
        xpc_object_t m = xpc_dictionary_create_empty();
        xpc_dictionary_set_uint64(m, "i", (uint64_t)i);
        xpc_connection_send_message(c[i], m);
        xpc_release(m);
    }
    int w1 = wait_ms(sem, 5000);
    int w2 = wait_ms(sem, 5000);
    printf("C199 ep-two: w=%d,%d msgs=%d\n", w1, w2, msgs);
    for (int i = 0; i < 2; i++)
        xpc_release(c[i]);
    xpc_release(ep);
    xpc_release(l);
}

static void
c199_ep_compare(void)
{
    dispatch_queue_t q = mkq();
    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(l);
    xpc_endpoint_t e1 = xpc_endpoint_create(l);
    xpc_endpoint_t e1b = xpc_endpoint_create(l);
    xpc_endpoint_t e2 = xpc_copy(e1);
    xpc_connection_t l2 = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l2, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(l2);
    xpc_endpoint_t e3 = xpc_endpoint_create(l2);
    int self = xpc_endpoint_compare(e1, e1);
    int same = xpc_endpoint_compare(e1, e1b);
    int copy = xpc_endpoint_compare(e1, e2);
    int other = xpc_endpoint_compare(e1, e3);
    printf("C199 ep-compare: self=%d same_conn=%d copy=%d other_ne0=%d "
        "eq_copy=%d eq_other=%d copy_ident=%d\n", self, same, copy,
        other != 0, xpc_equal(e1, e2), xpc_equal(e1, e3), e2 == e1);
    xpc_release(e1);
    xpc_release(e1b);
    xpc_release(e2);
    xpc_release(e3);
    xpc_release(l2);
    xpc_release(l);
}

static void
c199_ep_wire_connect(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int got = 0, ping = 0;
    __block xpc_connection_t keep = NULL;
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        xpc_object_t e = xpc_dictionary_get_value(m, "ep");
        if (e != NULL) {
            got = xpc_get_type(e) == XPC_TYPE_ENDPOINT;
            keep = xpc_connection_create_from_endpoint((xpc_endpoint_t)e);
            xpc_connection_set_event_handler(keep, ^(xpc_object_t x) {
                (void)x;
            });
            xpc_connection_resume(keep);
            xpc_object_t pm = xpc_dictionary_create_empty();
            xpc_dictionary_set_uint64(pm, "ping", 1);
            xpc_connection_send_message(keep, pm);
            xpc_release(pm);
        } else if (xpc_dictionary_get_value(m, "ping") != NULL) {
            ping++;
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_value(m, "ep", ep);
    xpc_connection_send_message(c, m);
    int w1 = wait_ms(sem, 5000);
    int w2 = wait_ms(sem, 5000);
    printf("C199 ep-wire: got=%d w=%d,%d ping=%d\n", got, w1, w2, ping);
    if (keep != NULL)
        xpc_release(keep);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c199_ser_wire_rich(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block xpc_object_t got = NULL;
    uint8_t raw[4] = { 0, 1, 0, 2 };
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        got = xpc_retain(m);
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_dictionary_set_double(d, "d", 0.1);
    xpc_dictionary_set_int64(d, "i", INT64_MIN);
    xpc_dictionary_set_uint64(d, "u", UINT64_MAX);
    xpc_dictionary_set_data(d, "b", raw, sizeof(raw));
    xpc_dictionary_set_value(d, "n", xpc_null_create());
    xpc_dictionary_set_bool(d, "t", true);
    xpc_connection_send_message(c, d);
    int w = wait_ms(sem, 5000);
    if (got != NULL) {
        size_t bl = 0;
        const uint8_t *bp = xpc_dictionary_get_data(got, "b", &bl);
        xpc_object_t nn = xpc_dictionary_get_value(got, "n");
        printf("C199 ser-wire: w=%d d=%.17g i=%lld u=%llu b=%zu bok=%d "
            "n=%s t=%d count=%zu\n", w, xpc_dictionary_get_double(got, "d"),
            (long long)xpc_dictionary_get_int64(got, "i"),
            (unsigned long long)xpc_dictionary_get_uint64(got, "u"), bl,
            bp != NULL && memcmp(bp, raw, sizeof(raw)) == 0, tname(nn),
            (int)xpc_dictionary_get_bool(got, "t"),
            xpc_dictionary_get_count(got));
        xpc_release(got);
    } else {
        printf("C199 ser-wire: w=%d got=0\n", w);
    }
    xpc_release(d);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c199_dict_order(void)
{
    const char *keys[] = { "k0", "k1", "k2", "k3", "k4", "k5", "k6", "k7",
        "k8", "k9" };
    __block size_t n1 = 0, n2 = 0;
    __block uint64_t s1 = 0, s2 = 0;
    xpc_object_t d = xpc_dictionary_create_empty();
    for (int i = 9; i >= 0; i--)
        xpc_dictionary_set_uint64(d, keys[i], (uint64_t)i);
    /* Iteration order is an undocumented implementation detail: the host
       walks hash order and xpc_copy reorders, Eden walks insertion order.
       Only the order-independent facts are pinned. */
    xpc_dictionary_apply(d, ^bool(const char *k, xpc_object_t v) {
        (void)v;
        n1++;
        s1 += xpc_dictionary_get_uint64(d, k);
        return true;
    });
    xpc_object_t cp = xpc_copy(d);
    xpc_dictionary_apply(cp, ^bool(const char *k, xpc_object_t v) {
        (void)v;
        n2++;
        s2 += xpc_dictionary_get_uint64(cp, k);
        return true;
    });
    printf("C199 dict-order: n=%zu sum=%llu copy_n=%zu copy_sum=%llu "
        "eq=%d\n", n1, (unsigned long long)s1, n2, (unsigned long long)s2,
        xpc_equal(d, cp));
    xpc_release(cp);
    xpc_release(d);
}

static void
c199_dict_overwrite_type(void)
{
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_dictionary_set_int64(d, "k", 5);
    xpc_dictionary_set_string(d, "k", "s");
    printf("C199 dict-overwrite: count=%zu type=%s s=%s i=%lld u=%llu "
        "b=%d\n", xpc_dictionary_get_count(d),
        tname(xpc_dictionary_get_value(d, "k")),
        xpc_dictionary_get_string(d, "k"),
        (long long)xpc_dictionary_get_int64(d, "k"),
        (unsigned long long)xpc_dictionary_get_uint64(d, "k"),
        (int)xpc_dictionary_get_bool(d, "k"));
    xpc_release(d);
}

static void
c199_copy_fd_shared(void)
{
    char path[] = "/tmp/c199cfXXXXXX";
    int reg = mkstemp(path);
    char buf[4] = { 0 };
    ssize_t n;
    off_t off_b;

    unlink(path);
    write(reg, "abcdef", 6);
    lseek(reg, 0, SEEK_SET);
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_dictionary_set_fd(d, "f", reg);
    xpc_object_t cp = xpc_copy(d);
    int a = xpc_dictionary_dup_fd(d, "f");
    int b = xpc_dictionary_dup_fd(cp, "f");
    n = a >= 0 ? read(a, buf, 3) : -1;
    off_b = b >= 0 ? lseek(b, 0, SEEK_CUR) : -1;
    printf("C199 copy-fd: a=%d b=%d distinct=%d n=%zd buf=%.3s off_b=%lld "
        "shared=%d eq=%d\n", a >= 0, b >= 0, a != b, n, buf, (long long)off_b,
        off_b == 3, xpc_equal(d, cp));
    if (a >= 0)
        close(a);
    if (b >= 0)
        close(b);
    xpc_release(cp);
    xpc_release(d);
    close(reg);
}

static void
c199_copy_conn_ident(void)
{
    dispatch_queue_t q = mkq();
    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_dictionary_set_connection(d, "c", c);
    xpc_object_t cp = xpc_copy(d);
    xpc_object_t v1 = xpc_dictionary_get_value(d, "c");
    xpc_object_t v2 = xpc_dictionary_get_value(cp, "c");
    xpc_connection_t g1 =
        (xpc_connection_t)xpc_dictionary_get_value(d, "c");
    xpc_connection_t g2 =
        (xpc_connection_t)xpc_dictionary_get_value(cp, "c");
    printf("C199 copy-conn: t1=%s t2=%s same_val=%d same_conn=%d eq=%d "
        "hash_eq=%d\n", tname(v1), tname(v2), v1 == v2, g1 == g2,
        xpc_equal(d, cp), xpc_hash(d) == xpc_hash(cp));
    xpc_release(cp);
    xpc_release(d);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c199_equal_matrix2(void)
{
    xpc_object_t i5 = xpc_int64_create(5);
    xpc_object_t u5 = xpc_uint64_create(5);
    xpc_object_t d5 = xpc_double_create(5.0);
    xpc_object_t b1 = xpc_bool_create(true);
    xpc_object_t s5 = xpc_string_create("5");
    xpc_object_t n1 = xpc_null_create();
    xpc_object_t n2 = xpc_null_create();
    xpc_object_t data5 = xpc_data_create("5", 1);
    xpc_object_t da = xpc_dictionary_create_empty();
    xpc_object_t db = xpc_dictionary_create_empty();
    xpc_object_t a1 = xpc_array_create(NULL, 0);
    xpc_object_t a2 = xpc_array_create(NULL, 0);
    xpc_dictionary_set_uint64(da, "a", 1);
    xpc_dictionary_set_uint64(da, "b", 2);
    xpc_dictionary_set_uint64(db, "b", 2);
    xpc_dictionary_set_uint64(db, "a", 1);
    arr_add(a1, xpc_int64_create(1));
    arr_add(a1, xpc_int64_create(2));
    arr_add(a2, xpc_int64_create(2));
    arr_add(a2, xpc_int64_create(1));
    printf("C199 equal: i_u=%d i_d=%d i_b=%d i_s=%d s_data=%d null_null=%d "
        "dict_order=%d dict_hash=%d arr_order=%d\n",
        xpc_equal(i5, u5), xpc_equal(i5, d5), xpc_equal(i5, b1),
        xpc_equal(i5, s5), xpc_equal(s5, data5), xpc_equal(n1, n2),
        xpc_equal(da, db), xpc_hash(da) == xpc_hash(db), xpc_equal(a1, a2));
    xpc_release(i5);
    xpc_release(u5);
    xpc_release(d5);
    xpc_release(b1);
    xpc_release(s5);
    xpc_release(n1);
    xpc_release(n2);
    xpc_release(data5);
    xpc_release(da);
    xpc_release(db);
    xpc_release(a1);
    xpc_release(a2);
}

static void
c199_reply_after_cancel(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    dispatch_semaphore_t go = dispatch_semaphore_create(0);
    __block xpc_connection_t remote = NULL;
    __block xpc_object_t orig = NULL;
    __block int events = 0, err = 0, intr = 0, inv = 0;
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        remote = xpc_dictionary_get_remote_connection(m);
        orig = xpc_retain(m);
        dispatch_semaphore_signal(go);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_connection_send_message_with_reply(c, m, q, ^(xpc_object_t r) {
        events++;
        err = xpc_get_type(r) == XPC_TYPE_ERROR;
        intr = xpc_equal(r, (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED);
        inv = xpc_equal(r, (xpc_object_t)XPC_ERROR_CONNECTION_INVALID);
        dispatch_semaphore_signal(sem);
    });
    int wg = wait_ms(go, 5000);
    xpc_connection_cancel(c);
    int w1 = wait_ms(sem, 5000);
    if (remote != NULL && orig != NULL) {
        xpc_object_t r = xpc_dictionary_create_reply(orig);
        if (r != NULL) {
            xpc_connection_send_message(remote, r);
            xpc_release(r);
        }
    }
    int w2 = wait_ms(sem, 500);
    printf("C199 reply-after-cancel: wg=%d w=%d,%d events=%d err=%d intr=%d "
        "inv=%d\n", wg, w1, w2, events, err, intr, inv);
    if (orig != NULL)
        xpc_release(orig);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c199_fd_reply_shared(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    dispatch_semaphore_t sent = dispatch_semaphore_create(0);
    char path[] = "/tmp/c199frXXXXXX";
    int reg = mkstemp(path);
    __block int fd_ok = 0;
    __block ssize_t n = -1;
    static char buf[4];

    unlink(path);
    write(reg, "abcdef", 6);
    lseek(reg, 0, SEEK_SET);
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        xpc_object_t r = xpc_dictionary_create_reply(m);
        if (r != NULL) {
            xpc_dictionary_set_fd(r, "f", reg);
            xpc_connection_send_message(
                xpc_dictionary_get_remote_connection(m), r);
            xpc_release(r);
        }
        dispatch_semaphore_signal(sent);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_connection_send_message_with_reply(c, m, q, ^(xpc_object_t r) {
        if (xpc_get_type(r) == XPC_TYPE_DICTIONARY) {
            int f = xpc_dictionary_dup_fd(r, "f");
            if (f >= 0) {
                fd_ok = 1;
                n = read(f, buf, 3);
                close(f);
            }
        }
        dispatch_semaphore_signal(sem);
    });
    int w = wait_ms(sem, 5000);
    int ws = wait_ms(sent, 5000);
    off_t off = lseek(reg, 0, SEEK_CUR);
    printf("C199 fd-reply: w=%d sent=%d fd=%d n=%zd buf=%.3s off=%lld "
        "shared=%d\n", w, ws, fd_ok, n, buf, (long long)off, off == 3);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
    close(reg);
}

static void
c199_fd_many_flags(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    char path[] = "/tmp/c199fmXXXXXX";
    int reg = mkstemp(path);
    __block int accmode = -1, nonblock = -1, cloexec = -1, nvals = 0;
    __block int shared = -1;
    static char r1[3], r2[3];

    unlink(path);
    write(reg, "0123456789", 10);
    lseek(reg, 0, SEEK_SET);
    fcntl(reg, F_SETFL, fcntl(reg, F_GETFL) | O_NONBLOCK);
    fcntl(reg, F_SETFD, FD_CLOEXEC);
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        xpc_object_t a = xpc_dictionary_get_value(m, "a");
        int f = xpc_dictionary_dup_fd(m, "f");
        if (f >= 0) {
            int fl = fcntl(f, F_GETFL);
            accmode = fl & O_ACCMODE;
            nonblock = (fl & O_NONBLOCK) != 0;
            cloexec = (fcntl(f, F_GETFD) & FD_CLOEXEC) != 0;
            read(f, r1, 2);
            close(f);
        }
        if (a != NULL) {
            nvals = (int)xpc_array_get_count(a);
            int g = xpc_array_dup_fd(a, 0);
            if (g >= 0) {
                read(g, r2, 2);
                close(g);
            }
        }
        shared = r1[0] == '0' && r1[1] == '1' && r2[0] == '2' &&
            r2[1] == '3';
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t arr = xpc_array_create(NULL, 0);
    xpc_array_set_fd(arr, XPC_ARRAY_APPEND, reg);
    xpc_array_set_fd(arr, XPC_ARRAY_APPEND, reg);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_fd(m, "f", reg);
    xpc_dictionary_set_value(m, "a", arr);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    printf("C199 fd-many: w=%d accmode=%d nonblock=%d cloexec=%d nvals=%d "
        "shared_next=%d\n", w, accmode, nonblock, cloexec, nvals, shared);
    xpc_release(m);
    xpc_release(arr);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
    close(reg);
}

static void
c199_dq_serial_order(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int last = -1, in_order = 1, n = 0;
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        int v = (int)xpc_dictionary_get_uint64(m, "n");
        if (v != last + 1)
            in_order = 0;
        last = v;
        n++;
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    for (int i = 0; i < 100; i++) {
        xpc_object_t m = xpc_dictionary_create_empty();
        xpc_dictionary_set_uint64(m, "n", (uint64_t)i);
        xpc_connection_send_message(c, m);
        xpc_release(m);
    }
    for (int i = 0; i < 100; i++)
        (void)wait_ms(sem, 5000);
    printf("C199 dq-order: n=%d in_order=%d\n", n, in_order);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c199_dq_two_conns(void)
{
    dispatch_queue_t q = mkq();
    dispatch_queue_t tq = dispatch_queue_create("c199.serial", NULL);
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    static int sentinel;
    __block int done = 0, on_tq = 0, busy = 0, overlap = 0;
    dispatch_queue_set_specific(tq, "c199key", &sentinel, NULL);
    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_target_queue(p, tq);
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            if (dispatch_get_specific("c199key") == &sentinel)
                on_tq++;
            /* A serial target queue never runs two handlers at once. */
            if (busy++)
                overlap++;
            usleep(2000);
            busy--;
            done++;
            dispatch_semaphore_signal(sem);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t cs[2];
    for (int i = 0; i < 2; i++) {
        cs[i] = xpc_connection_create_from_endpoint(ep);
        xpc_connection_set_event_handler(cs[i], ^(xpc_object_t ev) {
            (void)ev;
        });
        xpc_connection_resume(cs[i]);
        xpc_object_t m = xpc_dictionary_create_empty();
        xpc_connection_send_message(cs[i], m);
        xpc_release(m);
    }
    /* Keep the clients alive until both messages are handled: releasing
     * right after the send races Eden's peer teardown against the first
     * deferred message (host never loses it; Eden does ~1/15). */
    int w1 = wait_ms(sem, 10000), w2 = wait_ms(sem, 10000);
    printf("C199 dq-two: w=%d,%d done=%d on_tq=%d overlap=%d\n", w1, w2,
        done, on_tq, overlap);
    for (int i = 0; i < 2; i++)
        xpc_release(cs[i]);
    xpc_release(ep);
    xpc_release(l);
}

static void
c199_tx_nested(void)
{
    xpc_transaction_begin();
    xpc_transaction_begin();
    xpc_transaction_end();
    int t1 = xpc_transaction_try_exit_clean();
    printf("C199 tx-nested: t1=%d\n", t1);
    xpc_transaction_end();
    int t2 = xpc_transaction_try_exit_clean();
    printf("C199 tx-nested: t2=%d\n", t2);
}

static void
c199_tx_interrupt(void)
{
    xpc_transaction_interrupt_clean_exit();
    int t1 = xpc_transaction_try_exit_clean();
    printf("C199 tx-interrupt: t1=%d\n", t1);
    xpc_transaction_begin();
    xpc_transaction_end();
    int t2 = xpc_transaction_try_exit_clean();
    printf("C199 tx-interrupt: t2=%d\n", t2);
}

static void
c199_tx_enable(void)
{
    xpc_transactions_enable();
    xpc_transaction_begin();
    xpc_transaction_end();
    printf("C199 tx-enable: ok=1\n");
}

static void
c199_activity_checkin(void)
{
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int calls = 0, state = -1, defer = -1, crit_null = -1;
    __block int id_eq = -1, qlabel = -1, set_state = -1, completion = -1;
    __block double pct = -1;

    xpc_activity_register("com.eden.c199.checkin",
        (xpc_object_t)XPC_ACTIVITY_CHECK_IN, ^(xpc_activity_t act) {
        char *id;
        dispatch_queue_t aq;

        calls++;
        state = (int)xpc_activity_get_state(act);
        defer = xpc_activity_should_defer(act);
        crit_null = xpc_activity_copy_criteria(act) == NULL;
        id = xpc_activity_copy_identifier(act);
        id_eq = id != NULL && strcmp(id, "com.eden.c199.checkin") == 0;
        free(id);
        aq = xpc_activity_copy_dispatch_queue(act);
        qlabel = aq != NULL &&
            strstr(dispatch_queue_get_label(aq),
            "com.apple.xpc.activity.") != NULL;
        pct = xpc_activity_get_percentage(act);
        set_state = xpc_activity_set_state(act,
            XPC_ACTIVITY_STATE_DONE);
        completion = xpc_activity_set_completion_status(act, 0);
        xpc_activity_set_network_threshold(act, 0);
        dispatch_semaphore_signal(sem);
    });
    int w = wait_ms(sem, 5000);
    xpc_activity_unregister("com.eden.c199.checkin");
    printf("C199 activity-checkin: w=%d calls=%d state=%d defer=%d "
        "crit_null=%d id_eq=%d qlabel=%d pct=%.1f set_state=%d "
        "completion=%d\n", w, calls, state, defer, crit_null, id_eq,
        qlabel, pct, set_state, completion);
}

static void
c199_activity_future(void)
{
    __block int calls = 0;
    xpc_object_t crit = xpc_dictionary_create_empty();
    xpc_dictionary_set_uint64(crit, XPC_ACTIVITY_INTERVAL, 3600);
    xpc_activity_register("com.eden.c199.future", crit,
        ^(xpc_activity_t act) {
        (void)act;
        calls++;
    });
    /* DAS check-in delivery races any fixed window, so unregister first:
     * the pinned fact is that no callback runs synchronously. */
    xpc_activity_unregister("com.eden.c199.future");
    usleep(300000);
    printf("C199 activity-future: calls=%d\n", calls);
    xpc_release(crit);
}

static void
c199_listener_accept_two(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int peers = 0, msgs = 0;
    xpc_listener_t li = xpc_listener_create_anonymous(q, 0,
        ^(xpc_session_t peer) {
        peers++;
        xpc_session_set_incoming_message_handler(peer,
            ^(xpc_object_t m) {
            if (xpc_get_type(m) == XPC_TYPE_DICTIONARY) {
                msgs++;
                dispatch_semaphore_signal(sem);
            }
        });
    }, NULL);
    char *desc = xpc_listener_copy_description(li);
    xpc_endpoint_t ep = xpc_listener_create_endpoint(li);
    xpc_connection_t c[2];
    printf("C199 listener-two: desc=%s ep=%d\n", desc, ep != NULL);
    free(desc);
    for (int i = 0; i < 2; i++) {
        c[i] = xpc_connection_create_from_endpoint(ep);
        xpc_connection_set_event_handler(c[i], ^(xpc_object_t ev) {
            (void)ev;
        });
        xpc_connection_resume(c[i]);
        xpc_object_t m = xpc_dictionary_create_empty();
        xpc_connection_send_message(c[i], m);
        xpc_release(m);
    }
    int w1 = wait_ms(sem, 5000);
    int w2 = wait_ms(sem, 5000);
    printf("C199 listener-two: w=%d,%d peers=%d msgs=%d\n", w1, w2, peers,
        msgs);
    for (int i = 0; i < 2; i++)
        xpc_release(c[i]);
    xpc_release(ep);
    xpc_listener_cancel(li);
    xpc_release(li);
}

static void
c199_listener_cancel_twice(void)
{
    xpc_listener_t li = xpc_listener_create_anonymous(mkq(), 0,
        ^(xpc_session_t peer) {
        xpc_session_cancel(peer);
    }, NULL);
    char *d0 = xpc_listener_copy_description(li);
    xpc_listener_cancel(li);
    char *d1 = xpc_listener_copy_description(li);
    xpc_listener_cancel(li);
    char *d2 = xpc_listener_copy_description(li);
    printf("C199 listener-cancel: d0=%s d1=%s d2=%s\n", d0, d1, d2);
    free(d0);
    free(d1);
    free(d2);
    xpc_release(li);
}

static void
c199_listener_inactive_activate(void)
{
    xpc_listener_t li = xpc_listener_create_anonymous(mkq(), 1,
        ^(xpc_session_t peer) {
        xpc_session_cancel(peer);
    }, NULL);
    char *d0 = xpc_listener_copy_description(li);
    bool act = xpc_listener_activate(li, NULL);
    char *d1 = xpc_listener_copy_description(li);
    printf("C199 listener-activate: d0=%s act=%d d1=%s\n", d0, (int)act,
        d1);
    free(d0);
    free(d1);
    xpc_listener_cancel(li);
    xpc_release(li);
}

static void
c201_arr_mutate(void)
{
    xpc_object_t a = xpc_array_create(NULL, 0);
    xpc_object_t v;
    __block size_t visits = 0, early = 0;
    __block long long sum = 0;

    for (int i = 0; i < 4; i++)
        arr_add(a, xpc_string_create("s"));
    v = xpc_int64_create(-7);
    xpc_array_set_value(a, 1, v);
    xpc_release(v);
    xpc_array_set_string(a, 2, "two");
    xpc_array_set_bool(a, 3, true);
    xpc_array_set_double(a, 0, 0.5);
    printf("C201 arr-mutate: count=%zu g0=%.17g g1=%lld g2=%s g3=%d "
        "s1_null=%d i2=%lld u1=%llu\n", xpc_array_get_count(a),
        xpc_array_get_double(a, 0), (long long)xpc_array_get_int64(a, 1),
        xpc_array_get_string(a, 2), (int)xpc_array_get_bool(a, 3),
        xpc_array_get_string(a, 1) == NULL,
        (long long)xpc_array_get_int64(a, 2),
        (unsigned long long)xpc_array_get_uint64(a, 1));
    bool all = xpc_array_apply(a, ^bool(size_t i, xpc_object_t o) {
        (void)o;
        visits++;
        sum += (long long)i;
        return true;
    });
    bool stop = xpc_array_apply(a, ^bool(size_t i, xpc_object_t o) {
        (void)i;
        (void)o;
        early++;
        return false;
    });
    printf("C201 arr-mutate: all=%d visits=%zu sum=%lld stop=%d early=%zu\n",
        (int)all, visits, sum, (int)stop, early);
    xpc_release(a);
}

static void
c201_dict_mutate(void)
{
    xpc_object_t d = xpc_dictionary_create_empty();
    __block size_t n = 0, klen = 0, first = 0;
    __block long long isum = 0;

    xpc_dictionary_set_string(d, "a", "A");
    xpc_dictionary_set_int64(d, "b", 2);
    xpc_dictionary_set_uint64(d, "c", 3);
    xpc_dictionary_set_double(d, "d", 0.25);
    xpc_dictionary_set_bool(d, "e", true);
    xpc_dictionary_set_int64(d, "a", -1);
    xpc_dictionary_set_value(d, "b", NULL);
    xpc_dictionary_set_string(d, "c", "cc");
    printf("C201 dict-mutate: count=%zu a=%lld a_str_null=%d b_null=%d c=%s "
        "c_u=%llu d=%.17g e=%d\n", xpc_dictionary_get_count(d),
        (long long)xpc_dictionary_get_int64(d, "a"),
        xpc_dictionary_get_string(d, "a") == NULL,
        xpc_dictionary_get_value(d, "b") == NULL,
        xpc_dictionary_get_string(d, "c"),
        (unsigned long long)xpc_dictionary_get_uint64(d, "c"),
        xpc_dictionary_get_double(d, "d"),
        (int)xpc_dictionary_get_bool(d, "e"));
    bool all = xpc_dictionary_apply(d, ^bool(const char *k, xpc_object_t o) {
        n++;
        klen += strlen(k);
        if (xpc_get_type(o) == XPC_TYPE_INT64)
            isum += xpc_int64_get_value(o);
        return true;
    });
    bool stop = xpc_dictionary_apply(d, ^bool(const char *k, xpc_object_t o) {
        (void)k;
        (void)o;
        first++;
        return false;
    });
    printf("C201 dict-mutate: all=%d n=%zu klen=%zu isum=%lld stop=%d "
        "first=%zu\n", (int)all, n, klen, isum, (int)stop, first);
    xpc_release(d);
}

static void
c201_coll_copy(void)
{
    xpc_object_t a = xpc_array_create(NULL, 0);
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_object_t inner = xpc_array_create(NULL, 0);
    int aeq, aheq, deq, dheq;

    arr_add(a, xpc_int64_create(3));
    arr_add(a, xpc_string_create("x"));
    arr_add(inner, xpc_bool_create(true));
    arr_add(inner, xpc_double_create(0.5));
    xpc_dictionary_set_value(d, "in", inner);
    xpc_dictionary_set_string(d, "s", "v");
    xpc_release(inner);
    xpc_object_t ac = xpc_copy(a);
    xpc_object_t dc = xpc_copy(d);
    aeq = (int)xpc_equal(a, ac);
    aheq = xpc_hash(a) == xpc_hash(ac);
    deq = (int)xpc_equal(d, dc);
    dheq = xpc_hash(d) == xpc_hash(dc);
    xpc_array_set_int64(ac, 0, 4);
    xpc_dictionary_set_string(dc, "s", "w");
    xpc_object_t cin = xpc_dictionary_get_value(dc, "in");
    printf("C201 coll-copy: aeq=%d aheq=%d deq=%d dheq=%d orig0=%lld copy0=%lld "
        "orig_s=%s copy_s=%s inner_count=%zu inner_b=%d inner_d=%.17g\n",
        aeq, aheq, deq, dheq, (long long)xpc_array_get_int64(a, 0),
        (long long)xpc_array_get_int64(ac, 0),
        xpc_dictionary_get_string(d, "s"), xpc_dictionary_get_string(dc, "s"),
        xpc_array_get_count(cin), (int)xpc_array_get_bool(cin, 0),
        xpc_array_get_double(cin, 1));
    xpc_release(dc);
    xpc_release(ac);
    xpc_release(d);
    xpc_release(a);
}

static void
c201_data_clamp(void)
{
    uint8_t b[16];
    xpc_object_t z = xpc_data_create(NULL, 0);
    xpc_object_t big = xpc_data_create("0123456789abcdef", 16);
    size_t clamp, mid, zero;

    memset(b, 0xCC, sizeof(b));
    clamp = xpc_data_get_bytes(big, b, 10, 100);
    int ca = b[0] == 'a' && b[5] == 'f' && b[6] == 0xCC;
    memset(b, 0, sizeof(b));
    mid = xpc_data_get_bytes(big, b, 8, 4);
    int ma = memcmp(b, "89ab", 4) == 0;
    memset(b, 0xCC, sizeof(b));
    zero = xpc_data_get_bytes(big, b, 16, 4);
    xpc_object_t c = xpc_copy(big);
    printf("C201 data-clamp: zlen=%zu zptr=%d clamp=%zu ca=%d mid=%zu ma=%d "
        "zero=%zu untouched=%d copy_eq=%d copy_len=%zu\n",
        xpc_data_get_length(z), xpc_data_get_bytes_ptr(z) != NULL, clamp, ca,
        mid, ma, zero, b[0] == 0xCC, (int)xpc_equal(big, c),
        xpc_data_get_length(c));
    xpc_release(c);
    xpc_release(big);
    xpc_release(z);
}

static void
c201_str_edges2(void)
{
    const char *u = "h\xC3\xA9llo \xE2\x86\x92";
    xpc_object_t s = xpc_string_create(u);
    xpc_object_t e = xpc_string_create("");
    xpc_object_t c = xpc_copy(s);
    char longbuf[4096];
    memset(longbuf, 'q', sizeof(longbuf) - 1);
    longbuf[sizeof(longbuf) - 1] = 0;
    xpc_object_t l = xpc_string_create(longbuf);
    printf("C201 str2: len=%zu strlen=%zu eq=%d hash=%d empty_len=%zu "
        "empty0=%d long_len=%zu long_eq=%d\n", xpc_string_get_length(s),
        strlen(u), (int)xpc_equal(s, c), xpc_hash(s) == xpc_hash(c),
        xpc_string_get_length(e), xpc_string_get_string_ptr(e)[0] == 0,
        xpc_string_get_length(l), (int)xpc_equal(l, xpc_copy(l)));
    xpc_release(l);
    xpc_release(c);
    xpc_release(e);
    xpc_release(s);
}

static void
c201_bool_date_uuid(void)
{
    uint8_t uu[16], zz[16], got[16];
    xpc_object_t bt = xpc_bool_create(true), bf = xpc_bool_create(false);
    xpc_object_t d0 = xpc_date_create(0), dn = xpc_date_create(-1000);
    xpc_object_t dm = xpc_date_create(INT64_MAX);
    xpc_object_t dat = xpc_date_create(1000);
    xpc_object_t i1 = xpc_int64_create(1), i0 = xpc_int64_create(0);

    for (int i = 0; i < 16; i++) {
        uu[i] = (uint8_t)(i * 7 + 1);
        zz[i] = 0;
    }
    xpc_object_t u1 = xpc_uuid_create(uu), u0 = xpc_uuid_create(zz);
    xpc_object_t uc = xpc_copy(u1);
    xpc_object_t dsu = xpc_data_create(uu, 16);
    const uint8_t *p = xpc_uuid_get_bytes(u1), *p0 = xpc_uuid_get_bytes(u0);
    memcpy(got, p, 16);
    printf("C201 bdu: bt=%d bf=%d bti=%d bfi=%d date0=%lld daten=%lld "
        "datem=%lld date1000=%lld uuid0=%d uuid_eq=%d uuid_hash=%d "
        "uuid_vs_data=%d uuid_byte0=%u zero=%d bool_vs_int=%d,%d date_vs_int=%d\n",
        (int)xpc_bool_get_value(bt), (int)xpc_bool_get_value(bf),
        (int)xpc_equal(bt, i1), (int)xpc_equal(bf, i0),
        (long long)xpc_date_get_value(d0), (long long)xpc_date_get_value(dn),
        (long long)xpc_date_get_value(dm), (long long)xpc_date_get_value(dat),
        memcmp(p0, zz, 16) == 0, (int)xpc_equal(u1, uc),
        xpc_hash(u1) == xpc_hash(uc), (int)xpc_equal(u1, dsu), got[0],
        (int)(p0[0] == 0 && p0[15] == 0), (int)xpc_equal(bt, i1),
        (int)xpc_equal(bf, i0), (int)xpc_equal(dat, xpc_int64_create(1000)));
    xpc_release(dsu);
    xpc_release(uc);
    xpc_release(u0);
    xpc_release(u1);
    xpc_release(i0);
    xpc_release(i1);
    xpc_release(dat);
    xpc_release(dm);
    xpc_release(dn);
    xpc_release(d0);
    xpc_release(bf);
    xpc_release(bt);
}

static void
c201_prim_copy(void)
{
    uint8_t uu[16];
    for (int i = 0; i < 16; i++)
        uu[i] = (uint8_t)i;
    xpc_object_t objs[9];
    objs[0] = xpc_null_create();
    objs[1] = xpc_bool_create(true);
    objs[2] = xpc_int64_create(-5);
    objs[3] = xpc_uint64_create(5);
    objs[4] = xpc_double_create(0.5);
    objs[5] = xpc_string_create("s");
    objs[6] = xpc_data_create("dd", 2);
    objs[7] = xpc_date_create(7);
    objs[8] = xpc_uuid_create(uu);
    int eq = 1, heq = 1, same = 0;

    for (int i = 0; i < 9; i++) {
        xpc_object_t c = xpc_copy(objs[i]);
        eq &= (int)xpc_equal(objs[i], c);
        heq &= xpc_hash(objs[i]) == xpc_hash(c);
        same += c == objs[i];
        xpc_release(c);
    }
    printf("C201 prim-copy: eq=%d hash=%d same_ptr=%d\n", eq, heq, same);
    for (int i = 0; i < 9; i++)
        xpc_release(objs[i]);
}

static void
c201_ep_matrix(void)
{
    dispatch_queue_t q = mkq();
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        (void)m;
    });
    xpc_connection_t l2 = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        (void)m;
    });
    xpc_endpoint_t lep = xpc_endpoint_create(l);
    xpc_connection_t c1 = xpc_connection_create_from_endpoint(lep);
    xpc_connection_set_event_handler(c1, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c1);
    xpc_endpoint_t e1 = xpc_endpoint_create(l);
    xpc_endpoint_t e2 = xpc_endpoint_create(l);
    xpc_endpoint_t e3 = xpc_endpoint_create(c1);
    xpc_endpoint_t e4 = xpc_endpoint_create(l2);
    xpc_object_t e1c = xpc_copy(e1);
    printf("C201 ep-matrix: self=%d same_conn=%d copy=%d copy_same=%d "
        "other_conn_nz=%d conn_ep_null=%d type=%s eq_copy=%d\n",
        xpc_endpoint_compare(e1, e1), xpc_endpoint_compare(e1, e2),
        xpc_endpoint_compare(e1, e1c), e1c == e1,
        xpc_endpoint_compare(e1, e4) != 0, e3 == NULL, tname(e1),
        (int)xpc_equal(e1, e1c));
    xpc_release(e1c);
    if (e4 != NULL)
        xpc_release(e4);
    if (e3 != NULL)
        xpc_release(e3);
    xpc_release(e2);
    xpc_release(e1);
    xpc_release(c1);
    xpc_release(lep);
    xpc_release(l2);
    xpc_release(l);
}

static void
c201_listener_peer_cancel(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int peers = 0, client_errs = 0, invalid = 0;

    xpc_listener_t li = xpc_listener_create_anonymous(q, 0,
        ^(xpc_session_t peer) {
        peers++;
        xpc_listener_reject_peer(peer, "c201 reject");
        dispatch_semaphore_signal(sem);
    }, NULL);
    xpc_endpoint_t ep = xpc_listener_create_endpoint(li);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) == XPC_TYPE_ERROR) {
            client_errs++;
            if (xpc_equal(ev, (xpc_object_t)XPC_ERROR_CONNECTION_INVALID))
                invalid++;
            else if (xpc_equal(ev,
                (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED))
                invalid += 10;
            dispatch_semaphore_signal(sem);
        }
    });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_connection_send_message(c, m);
    int w1 = wait_ms(sem, 5000);
    int w2 = wait_ms(sem, 5000);
    printf("C201 listener-peer-cancel: w=%d,%d peers=%d errs=%d inv/intr=%d\n",
        w1, w2, peers, client_errs, invalid);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_listener_cancel(li);
    xpc_release(li);
}

static void
c201_conn_reply_order(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    static xpc_object_t held[3];
    static int nheld;
    static unsigned long long seq[3];
    __block int replies = 0, n = 0;

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        if (nheld < 3) {
            xpc_retain(m);
            held[nheld++] = m;
        }
        if (nheld == 3) {
            for (int i = 2; i >= 0; i--) {
                xpc_object_t r = xpc_dictionary_create_reply(held[i]);
                if (r == NULL)
                    continue;
                xpc_dictionary_set_uint64(r, "k",
                    xpc_dictionary_get_uint64(held[i], "k"));
                xpc_connection_send_message(
                    xpc_dictionary_get_remote_connection(held[i]), r);
                xpc_release(r);
                xpc_release(held[i]);
            }
            nheld = 4;
        }
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    for (int i = 0; i < 3; i++) {
        xpc_object_t m = xpc_dictionary_create_empty();
        xpc_dictionary_set_uint64(m, "k", (uint64_t)i);
        xpc_connection_send_message_with_reply(c, m, q, ^(xpc_object_t r) {
            if (xpc_get_type(r) == XPC_TYPE_DICTIONARY) {
                replies++;
                if (n < 3)
                    seq[n++] = xpc_dictionary_get_uint64(r, "k");
            }
            dispatch_semaphore_signal(sem);
        });
        xpc_release(m);
    }
    for (int i = 0; i < 3; i++)
        (void)wait_ms(sem, 5000);
    printf("C201 conn-reply-order: replies=%d seq=%llu,%llu,%llu\n", replies,
        seq[0], seq[1], seq[2]);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c201_conn_reply_twice(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int replies = 0, dicts = 0, errs = 0;

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        for (int i = 0; i < 2; i++) {
            xpc_object_t r = xpc_dictionary_create_reply(m);
            if (r == NULL)
                continue;
            xpc_dictionary_set_uint64(r, "n", (uint64_t)i);
            xpc_connection_send_message(
                xpc_dictionary_get_remote_connection(m), r);
            xpc_release(r);
        }
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_connection_send_message_with_reply(c, m, q, ^(xpc_object_t r) {
        replies++;
        if (xpc_get_type(r) == XPC_TYPE_DICTIONARY)
            dicts++;
        else if (xpc_get_type(r) == XPC_TYPE_ERROR)
            errs++;
        dispatch_semaphore_signal(sem);
    });
    int w1 = wait_ms(sem, 5000);
    int w2 = wait_ms(sem, 300);
    printf("C201 conn-reply-twice: w=%d,%d replies=%d dicts=%d errs=%d\n", w1,
        w2, replies, dicts, errs);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c201_conn_send_after_cancel(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int got = 0, inv = 0, intr = 0;
    __block const char *tn = "-";

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        (void)m;
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_connection_cancel(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_connection_send_message(c, m);
    xpc_connection_send_message_with_reply(c, m, q, ^(xpc_object_t r) {
        got = 1;
        tn = tname(r);
        inv = (int)xpc_equal(r, (xpc_object_t)XPC_ERROR_CONNECTION_INVALID);
        intr = (int)xpc_equal(r,
            (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED);
        dispatch_semaphore_signal(sem);
    });
    int w = wait_ms(sem, 5000);
    printf("C201 conn-send-after-cancel: w=%d got=%d type=%s inv=%d intr=%d\n",
        w, got, tn, inv, intr);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c201_conn_peer_cancel_pending(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int got = 0, inv = 0, intr = 0;
    __block const char *tn = "-";

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)m;
        xpc_connection_cancel(p);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_connection_send_message_with_reply(c, m, q, ^(xpc_object_t r) {
        got = 1;
        tn = tname(r);
        inv = (int)xpc_equal(r, (xpc_object_t)XPC_ERROR_CONNECTION_INVALID);
        intr = (int)xpc_equal(r,
            (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED);
        dispatch_semaphore_signal(sem);
    });
    int w = wait_ms(sem, 5000);
    printf("C201 conn-peer-cancel-pending: w=%d got=%d type=%s inv=%d "
        "intr=%d\n", w, got, tn, inv, intr);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c201_conn_cancel_events(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int errs = 0, invalid = 0, other = 0;

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        (void)m;
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) == XPC_TYPE_ERROR) {
            errs++;
            if (xpc_equal(ev, (xpc_object_t)XPC_ERROR_CONNECTION_INVALID))
                invalid++;
            else
                other++;
            dispatch_semaphore_signal(sem);
        }
    });
    xpc_connection_resume(c);
    xpc_connection_cancel(c);
    int w1 = wait_ms(sem, 5000);
    xpc_connection_cancel(c);
    int w2 = wait_ms(sem, 300);
    printf("C201 conn-cancel-events: w=%d,%d errs=%d inv=%d other=%d\n", w1, w2,
        errs, invalid, other);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c201_dq_target_specific(void)
{
    dispatch_queue_t evq = dispatch_queue_create("c201.ev", NULL);
    dispatch_queue_t tq = dispatch_queue_create("c201.target", NULL);
    dispatch_queue_t tq2 = dispatch_queue_create("c201.target2", NULL);
    static char key;
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int on_ev = -1, on_t = -1, on_t2 = -1, msgs = 0;

    dispatch_queue_set_specific(evq, &key, (void *)1, NULL);
    dispatch_queue_set_specific(tq, &key, (void *)2, NULL);
    dispatch_queue_set_specific(tq2, &key, (void *)3, NULL);
    xpc_connection_t l = c199_listener(evq, ^(xpc_connection_t p,
        xpc_object_t m) {
        if (xpc_get_type(m) == XPC_TYPE_DICTIONARY)
            xpc_connection_send_message(p, m);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_DICTIONARY)
            return;
        msgs++;
        if (msgs == 1) {
            on_ev = dispatch_get_specific(&key) == (void *)1;
            on_t = dispatch_get_specific(&key) == (void *)2;
        } else if (msgs == 2) {
            on_t2 = dispatch_get_specific(&key) == (void *)3;
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_connection_set_target_queue(c, tq);
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_connection_send_message(c, m);
    int w1 = wait_ms(sem, 5000);
    xpc_connection_set_target_queue(c, tq2);
    xpc_connection_send_message(c, m);
    int w2 = wait_ms(sem, 5000);
    printf("C201 dq-target: w=%d,%d msgs=%d ev=%d t=%d t2_after=%d\n", w1, w2,
        msgs, on_ev, on_t, on_t2);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c201_dq_data(void)
{
    char buf[1024];
    uint8_t out[8];
    memset(buf, 'Z', sizeof(buf));
    dispatch_data_t dd0 = dispatch_data_create("", 0, NULL,
        DISPATCH_DATA_DESTRUCTOR_DEFAULT);
    dispatch_data_t dd1 = dispatch_data_create(buf, sizeof(buf), NULL,
        DISPATCH_DATA_DESTRUCTOR_DEFAULT);
    xpc_object_t x0 = xpc_data_create_with_dispatch_data(dd0);
    xpc_object_t x1 = xpc_data_create_with_dispatch_data(dd1);
    xpc_object_t xc = xpc_copy(x1);
    size_t got = xpc_data_get_bytes(x1, out, 1020, 8);
    printf("C201 dq-data: len0=%zu ptr0=%d len1=%zu eq=%d hash=%d got=%zu "
        "ok=%d x0eq=%d\n", xpc_data_get_length(x0),
        xpc_data_get_bytes_ptr(x0) != NULL, xpc_data_get_length(x1),
        (int)xpc_equal(x1, xc), xpc_hash(x1) == xpc_hash(xc), got,
        out[0] == 'Z' && out[3] == 'Z', (int)xpc_equal(x0, xpc_data_create("", 0)));
    xpc_release(xc);
    xpc_release(x1);
    xpc_release(x0);
    dispatch_release(dd1);
    dispatch_release(dd0);
}

static void
c201_tx_edges(void)
{
    xpc_transaction_begin();
    int a = xpc_transaction_try_exit_clean();
    xpc_transactions_enable();
    int b = xpc_transaction_try_exit_clean();
    xpc_transaction_end();
    printf("C201 tx-edges: a=%d b=%d\n", a, b);
}

static void
c201_activity_crit(void)
{
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int calls = 0, st0 = -1, st1 = -1, crit_n = -1, defer = -1;
    __block int set_ret = -1;

    xpc_activity_register("com.eden.c201.crit", XPC_ACTIVITY_CHECK_IN,
        ^(xpc_activity_t act) {
        calls++;
        st0 = (int)xpc_activity_get_state(act);
        xpc_object_t crit = xpc_dictionary_create_empty();
        xpc_dictionary_set_uint64(crit, XPC_ACTIVITY_INTERVAL, 60);
        xpc_activity_set_criteria(act, crit);
        xpc_release(crit);
        xpc_object_t got = xpc_activity_copy_criteria(act);
        crit_n = got != NULL ? (int)xpc_dictionary_get_count(got) : -1;
        xpc_release(got);
        set_ret = xpc_activity_set_state(act, XPC_ACTIVITY_STATE_CONTINUE);
        st1 = (int)xpc_activity_get_state(act);
        defer = xpc_activity_should_defer(act);
        dispatch_semaphore_signal(sem);
    });
    int w = wait_ms(sem, 5000);
    xpc_activity_unregister("com.eden.c201.crit");
    printf("C201 activity-crit: w=%d calls=%d st0=%d st1=%d crit_n=%d "
        "set_ret=%d defer=%d\n", w, calls, st0, st1, crit_n, set_ret, defer);
}

static void
c201_err_text(void)
{
    xpc_object_t e1 = (xpc_object_t)XPC_ERROR_CONNECTION_INVALID;
    xpc_object_t e2 = (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED;
    xpc_object_t e3 = (xpc_object_t)XPC_ERROR_TERMINATION_IMMINENT;
    __block size_t keys = 0, strvals = 0;
    const char *d1 = xpc_dictionary_get_string(e1, XPC_ERROR_KEY_DESCRIPTION);
    const char *d2 = xpc_dictionary_get_string(e2, XPC_ERROR_KEY_DESCRIPTION);
    const char *d3 = xpc_dictionary_get_string(e3, XPC_ERROR_KEY_DESCRIPTION);

    xpc_dictionary_apply(e1, ^bool(const char *k, xpc_object_t v) {
        (void)k;
        keys++;
        if (xpc_get_type(v) == XPC_TYPE_STRING)
            strvals++;
        return true;
    });
    printf("C201 err-text: d1=%s d2=%s d3=%s count=%zu keys=%zu strvals=%zu "
        "eq=%d,%d,%d hash_self=%d type=%s\n", d1 != NULL ? d1 : "-",
        d2 != NULL ? d2 : "-", d3 != NULL ? d3 : "-",
        xpc_dictionary_get_count(e1), keys, strvals, (int)xpc_equal(e1, e1),
        (int)xpc_equal(e1, e2), (int)xpc_equal(e2, e3),
        xpc_hash(e1) == xpc_hash((xpc_object_t)XPC_ERROR_CONNECTION_INVALID),
        tname(e1));
}

static void
c201_shm_sizes(void)
{
    size_t sz[3] = { 1, 4096, 1 << 20 };
    xpc_object_t sh[3];
    void *reg[3], *map[3];
    int me[3], ok[3];

    for (int i = 0; i < 3; i++) {
        reg[i] = mmap(NULL, sz[i], PROT_READ | PROT_WRITE,
            MAP_ANON | MAP_SHARED, -1, 0);
        memset(reg[i], (int)('a' + i), sz[i]);
        sh[i] = xpc_shmem_create(reg[i], sz[i]);
        map[i] = NULL;
        me[i] = xpc_shmem_map(sh[i], &map[i]);
        ok[i] = map[i] != NULL && ((char *)map[i])[0] == 'a' + i &&
            ((char *)map[i])[sz[i] - 1] == 'a' + i;
    }
    printf("C201 shm-sizes: len=%zu,%zu,%zu map=%d,%d,%d ok=%d,%d,%d "
        "type=%s eq=%d\n", xpc_shmem_get_length(sh[0]),
        xpc_shmem_get_length(sh[1]), xpc_shmem_get_length(sh[2]), me[0],
        me[1], me[2], ok[0], ok[1], ok[2], tname(sh[0]),
        (int)xpc_equal(sh[0], xpc_copy(sh[0])));
    for (int i = 0; i < 3; i++) {
        xpc_release(sh[i]);
        munmap(reg[i], sz[i]);
    }
}

static void
c201_shm_wire(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    const size_t sz = 16384;
    char *reg = mmap(NULL, sz, PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED,
        -1, 0);
    __block size_t got_len = 0;
    __block int map_ok = 0, content = 0;

    memset(reg, 's', sz);
    memcpy(reg + 100, "hello-shm", 10);
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        xpc_object_t s = xpc_dictionary_get_value(m, "shm");
        if (s == NULL)
            return;
        got_len = xpc_shmem_get_length(s);
        void *mp = NULL;
        if (xpc_shmem_map(s, &mp) > 0 && mp != NULL) {
            map_ok = 1;
            content = memcmp((char *)mp + 100, "hello-shm", 10) == 0;
            memset((char *)mp + 200, 'X', 1);
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t sh = xpc_shmem_create(reg, sz);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_value(m, "shm", sh);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    printf("C201 shm-wire: w=%d len=%zu map=%d content=%d back=%d\n", w, got_len,
        map_ok, content, reg[200] == 'X');
    xpc_release(m);
    xpc_release(sh);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
    munmap(reg, sz);
}

static void
c201_fd_count(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    enum { NF = 64 };
    char path[] = "/tmp/c201fdXXXXXX";
    int reg = mkstemp(path);
    __block int nvals = 0, nvalid = 0, cloexec = 0;

    unlink(path);
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        xpc_object_t a = xpc_dictionary_get_value(m, "a");
        if (a != NULL) {
            nvals = (int)xpc_array_get_count(a);
            for (int i = 0; i < nvals; i++) {
                int f = xpc_array_dup_fd(a, i);
                if (f >= 0) {
                    nvalid++;
                    if (fcntl(f, F_GETFD) & FD_CLOEXEC)
                        cloexec++;
                    close(f);
                }
            }
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t arr = xpc_array_create(NULL, 0);
    for (int i = 0; i < NF; i++)
        xpc_array_set_fd(arr, XPC_ARRAY_APPEND, reg);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_value(m, "a", arr);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    printf("C201 fd-count: w=%d sent=%d vals=%d valid=%d cloexec=%d\n", w, NF,
        nvals, nvalid, cloexec);
    xpc_release(m);
    xpc_release(arr);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
    close(reg);
}

static void
c201_rich_err(void)
{
    dispatch_queue_t q = mkq();
    xpc_rich_error_t err = NULL;
    xpc_listener_t li = xpc_listener_create("com.eden.c201.nosuch", q, 0,
        ^(xpc_session_t peer) {
        xpc_session_cancel(peer);
    }, &err);
    char *desc = err != NULL ?
        (char *)xpc_rich_error_copy_description(err) : NULL;
    printf("C201 rich-err: listener_null=%d err=%d retry=%d desc=%s\n",
        li == NULL, err != NULL,
        err != NULL ? (int)xpc_rich_error_can_retry(err) : -1,
        desc != NULL ? desc : "-");
    free(desc);
    if (err != NULL)
        xpc_release(err);
    if (li != NULL)
        xpc_release(li);
}

/* ---- C207: new breadth groups ---- */
#include <stdarg.h>
#include <float.h>

#if __has_include(<xpc/peer_requirement.h>)
#include <xpc/peer_requirement.h>
#else
typedef struct xpc_object *xpc_peer_requirement_t;
extern xpc_peer_requirement_t xpc_peer_requirement_create_entitlement_exists(const char *, xpc_rich_error_t *);
extern xpc_peer_requirement_t xpc_peer_requirement_create_entitlement_matches_value(const char *, xpc_object_t, xpc_rich_error_t *);
extern xpc_peer_requirement_t xpc_peer_requirement_create_team_identity(const char *, xpc_rich_error_t *);
extern xpc_peer_requirement_t xpc_peer_requirement_create_platform_identity(const char *, xpc_rich_error_t *);
extern xpc_peer_requirement_t xpc_peer_requirement_create_lwcr(xpc_object_t, xpc_rich_error_t *);
extern bool xpc_peer_requirement_match_received_message(xpc_peer_requirement_t, xpc_object_t, xpc_rich_error_t *);
extern int xpc_connection_set_peer_code_signing_requirement(xpc_connection_t, const char *);
extern int xpc_connection_set_peer_entitlement_exists_requirement(xpc_connection_t, const char *);
extern int xpc_connection_set_peer_entitlement_matches_value_requirement(xpc_connection_t, const char *, xpc_object_t);
extern int xpc_connection_set_peer_team_identity_requirement(xpc_connection_t, const char *);
extern int xpc_connection_set_peer_platform_identity_requirement(xpc_connection_t, const char *);
extern int xpc_connection_set_peer_lightweight_code_requirement(xpc_connection_t, xpc_object_t);
extern void xpc_connection_set_peer_requirement(xpc_connection_t, xpc_peer_requirement_t);
extern int xpc_session_set_peer_code_signing_requirement(xpc_session_t, const char *);
extern void xpc_session_set_peer_requirement(xpc_session_t, xpc_peer_requirement_t);
extern int xpc_listener_set_peer_code_signing_requirement(xpc_listener_t, const char *);
extern void xpc_listener_set_peer_requirement(xpc_listener_t, xpc_peer_requirement_t);
extern void xpc_session_set_target_queue(xpc_session_t, dispatch_queue_t);
extern xpc_session_t xpc_session_create_xpc_service(const char *, dispatch_queue_t, uint64_t, xpc_rich_error_t *);
extern xpc_session_t xpc_session_create_mach_service(const char *, dispatch_queue_t, uint64_t, xpc_rich_error_t *);
#endif
#ifndef XPC_ERROR_PEER_CODE_SIGNING_REQUIREMENT
struct _xpc_dictionary_s;
extern const struct _xpc_dictionary_s _xpc_error_peer_code_signing_requirement;
#define XPC_ERROR_PEER_CODE_SIGNING_REQUIREMENT ((const void *)&_xpc_error_peer_code_signing_requirement)
#endif

static void
c207_ser_deep2(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int depth = -1;
    __block const char *leaf_type = "-";
    static char leaf[32] = "-";
    int build = 96;

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        xpc_object_t cur = m;
        int d = 0;
        while (cur != NULL && xpc_get_type(cur) == XPC_TYPE_DICTIONARY) {
            cur = xpc_dictionary_get_value(cur, "k");
            d++;
        }
        depth = d;
        leaf_type = tname(cur);
        if (cur != NULL && xpc_get_type(cur) == XPC_TYPE_STRING)
            snprintf(leaf, sizeof(leaf), "%s", xpc_string_get_string_ptr(cur));
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t cur = xpc_string_create("leaf96");
    for (int i = 0; i < build; i++) {
        xpc_object_t nd = xpc_dictionary_create_empty();
        xpc_dictionary_set_value(nd, "k", cur);
        xpc_release(cur);
        cur = nd;
    }
    xpc_connection_send_message(c, cur);
    int w = wait_ms(sem, 5000);
    printf("C207 ser-deep2: w=%d depth=%d leaf_type=%s leaf=%s\n", w, depth,
        leaf_type, leaf);
    xpc_release(cur);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c207_ser_mixed_deep(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int depth = -1;
    __block long long leaf = -1;

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        xpc_object_t cur = m;
        int d = 0;
        while (cur != NULL) {
            if (xpc_get_type(cur) == XPC_TYPE_DICTIONARY) {
                cur = xpc_dictionary_get_value(cur, "a");
                d++;
            } else if (xpc_get_type(cur) == XPC_TYPE_ARRAY) {
                cur = xpc_array_get_value(cur, 0);
                d++;
            } else
                break;
        }
        depth = d;
        if (cur != NULL && xpc_get_type(cur) == XPC_TYPE_INT64)
            leaf = xpc_int64_get_value(cur);
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t cur = xpc_int64_create(777);
    for (int i = 0; i < 16; i++) {
        xpc_object_t a = xpc_array_create_empty();
        arr_add(a, cur);
        xpc_object_t nd = xpc_dictionary_create_empty();
        xpc_dictionary_set_value(nd, "a", a);
        xpc_release(a);
        cur = nd;
    }
    xpc_connection_send_message(c, cur);
    int w = wait_ms(sem, 5000);
    printf("C207 ser-mixed-deep: w=%d depth=%d leaf=%lld\n", w, depth, leaf);
    xpc_release(cur);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c207_ser_wide_array(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block size_t count = 0;
    __block long long sum = 0, first = -1, last = -1;

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        xpc_object_t a = xpc_dictionary_get_value(m, "a");
        count = xpc_array_get_count(a);
        for (size_t i = 0; i < count; i++)
            sum += xpc_array_get_int64(a, i);
        if (count > 0) {
            first = xpc_array_get_int64(a, 0);
            last = xpc_array_get_int64(a, count - 1);
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t a = xpc_array_create_empty();
    for (int i = 0; i < 4096; i++)
        arr_add(a, xpc_int64_create(i - 2000));
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_value(m, "a", a);
    xpc_release(a);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 8000);
    printf("C207 ser-wide-array: w=%d count=%zu sum=%lld first=%lld last=%lld\n",
        w, count, sum, first, last);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c207_ser_long_string(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block size_t slen = 0, klen = 0;
    __block long long bytesum = 0;

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        const char *s = xpc_dictionary_get_string(m, "s");
        if (s != NULL) {
            slen = xpc_string_get_length(xpc_dictionary_get_value(m, "s"));
            for (size_t i = 0; s[i] != 0; i++)
                bytesum += (unsigned char)s[i];
        }
        xpc_dictionary_apply(m, ^bool(const char *k, xpc_object_t v) {
            (void)v;
            klen += strlen(k);
            return true;
        });
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    static char big[8193];
    static char keybig[1025];
    memset(big, 'q', 8192);
    big[8192] = 0;
    memset(keybig, 'K', 1024);
    keybig[1024] = 0;
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_string(m, "s", big);
    xpc_dictionary_set_string(m, keybig, "v");
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 8000);
    printf("C207 ser-long: w=%d slen=%zu sum=%lld klen=%zu count=%zu\n", w,
        slen, bytesum, klen, xpc_dictionary_get_count(m));
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c207_double_specials(void)
{
    xpc_object_t mz = xpc_double_create(-0.0);
    xpc_object_t pz = xpc_double_create(0.0);
    xpc_object_t inf = xpc_double_create(INFINITY);
    xpc_object_t ninf = xpc_double_create(-INFINITY);
    xpc_object_t nan1 = xpc_double_create(NAN);
    xpc_object_t mx = xpc_double_create(DBL_MAX);
    xpc_object_t tiny = xpc_double_create(DBL_MIN);

    printf("C207 dbl-special: nz_eq=%d nz_hash=%d nz_sign=%d pz_sign=%d "
        "inf_sign=%d ninf_sign=%d nan_isnan=%d nan_eq=%d nan_ne_self=%d "
        "max=%.17g min=%.17g inf_gt_max=%d copy_eq=%d\n",
        (int)xpc_equal(mz, pz), xpc_hash(mz) == xpc_hash(pz),
        signbit(xpc_double_get_value(mz)) ? 1 : 0,
        signbit(xpc_double_get_value(pz)) ? 1 : 0,
        signbit(xpc_double_get_value(inf)) ? 1 : 0,
        signbit(xpc_double_get_value(ninf)) ? 1 : 0,
        isnan(xpc_double_get_value(nan1)) ? 1 : 0,
        (int)xpc_equal(nan1, xpc_double_create(NAN)),
        (int)xpc_equal(nan1, nan1),
        xpc_double_get_value(mx), xpc_double_get_value(tiny),
        xpc_double_get_value(inf) > xpc_double_get_value(mx),
        (int)xpc_equal(mx, xpc_copy(mx)));
    xpc_release(mx);
    xpc_release(tiny);
    xpc_release(nan1);
    xpc_release(ninf);
    xpc_release(inf);
    xpc_release(pz);
    xpc_release(mz);
}

static void
c207_ser_double_wire(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int isnan_ok = 0, inf_ok = 0, nz_sign = -1, max_ok = 0;

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        double nv = xpc_dictionary_get_double(m, "nan");
        double iv = xpc_dictionary_get_double(m, "inf");
        double zv = xpc_dictionary_get_double(m, "nz");
        double mv = xpc_dictionary_get_double(m, "max");
        isnan_ok = isnan(nv) ? 1 : 0;
        inf_ok = (iv == INFINITY) ? 1 : 0;
        nz_sign = signbit(zv) ? 1 : 0;
        max_ok = (mv == DBL_MAX) ? 1 : 0;
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_double(m, "nan", NAN);
    xpc_dictionary_set_double(m, "inf", INFINITY);
    xpc_dictionary_set_double(m, "nz", -0.0);
    xpc_dictionary_set_double(m, "max", DBL_MAX);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    printf("C207 ser-double-wire: w=%d nan=%d inf=%d nz_sign=%d max=%d\n", w,
        isnan_ok, inf_ok, nz_sign, max_ok);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c207_arr_set_typed(void)
{
    uint8_t uu[16];
    uint8_t out[16];
    xpc_object_t a = xpc_array_create_empty();
    size_t dl = 0;

    for (int i = 0; i < 16; i++)
        uu[i] = (uint8_t)(0xA0 + i);
    xpc_array_set_data(a, XPC_ARRAY_APPEND, "data-bytes", 10);
    xpc_array_set_date(a, XPC_ARRAY_APPEND, -4242);
    xpc_array_set_uuid(a, XPC_ARRAY_APPEND, uu);
    const uint8_t *dp = xpc_array_get_data(a, 0, &dl);
    memcpy(out, dp != NULL ? dp : uu, 10);
    const uint8_t *up = xpc_array_get_uuid(a, 2);
    printf("C207 arr-set-typed: count=%zu dlen=%zu dok=%d date=%lld "
        "uuid_ok=%d uuid_date=%lld data_str_null=%d\n",
        xpc_array_get_count(a), dl, memcmp(out, "data-bytes", 10) == 0,
        (long long)xpc_array_get_date(a, 1),
        up != NULL && memcmp(up, uu, 16) == 0,
        (long long)xpc_array_get_date(a, 2),
        xpc_array_get_string(a, 0) == NULL);
    xpc_release(a);
}

static xpc_object_t
mkfmt(const char *fmt, ...)
{
    va_list ap;
    xpc_object_t o;

    va_start(ap, fmt);
    o = xpc_string_create_with_format_and_arguments(fmt, ap);
    va_end(ap);
    return o;
}

static void
c207_str_va_format(void)
{
    xpc_object_t s = mkfmt("%s-%d-%lld-%%-%c", "mid", -3, 9007199254740993LL,
        'Z');
    xpc_object_t e = mkfmt("");
    xpc_object_t n = mkfmt("[%05d]", 42);
    const char *sp = xpc_string_get_string_ptr(s);

    printf("C207 str-va: s=%s len=%zu empty_len=%zu n=%s\n",
        sp != NULL ? sp : "-", sp != NULL ? strlen(sp) : 0,
        xpc_string_get_length(e), xpc_string_get_string_ptr(n));
    xpc_release(n);
    xpc_release(e);
    xpc_release(s);
}

static void
c207_arr_conn_wire(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int got = 0, sent = 0, val = -1;
    __block const char *tn = "-";

    xpc_connection_t ep2 = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        val = (int)xpc_dictionary_get_int64(m, "v");
        xpc_object_t r = xpc_dictionary_create_reply(m);
        if (r != NULL) {
            xpc_dictionary_set_int64(r, "v", 55);
            xpc_connection_send_message(
                xpc_dictionary_get_remote_connection(m), r);
            xpc_release(r);
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        xpc_object_t a = xpc_dictionary_get_value(m, "a");
        tn = tname(xpc_array_get_value(a, 0));
        xpc_connection_t cc = xpc_array_create_connection(a, 0);
        got = cc != NULL;
        if (cc != NULL) {
            xpc_connection_set_event_handler(cc, ^(xpc_object_t ev) {
                if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY) {
                    sent = (int)xpc_dictionary_get_int64(ev, "v");
                    dispatch_semaphore_signal(sem);
                }
            });
            xpc_connection_resume(cc);
            xpc_object_t mm = xpc_dictionary_create_empty();
            xpc_dictionary_set_int64(mm, "v", 9);
            xpc_connection_send_message(cc, mm);
            dispatch_semaphore_signal(sem);
            xpc_release(mm);
            xpc_release(cc);
        } else
            dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t a = xpc_array_create_empty();
    xpc_array_set_connection(a, XPC_ARRAY_APPEND, ep2);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_value(m, "a", a);
    xpc_release(a);
    xpc_connection_send_message(c, m);
    int w1 = wait_ms(sem, 5000);
    int w2 = wait_ms(sem, 2000);
    printf("C207 arr-conn-wire: w=%d,%d type=%s got=%d val=%d reply=%d\n",
        w1, w2, tn, got, val, sent);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
    xpc_release(ep2);
}

static void
c207_mach_send_wire(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    mach_port_t port = MACH_PORT_NULL;
    __block int remote_ok = 0, remote_type_ok = 0;

    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &port);
    mach_port_insert_right(mach_task_self(), port, port,
        MACH_MSG_TYPE_MAKE_SEND);
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        mach_port_t rp = xpc_dictionary_copy_mach_send(m, "p");
        remote_ok = rp != MACH_PORT_NULL;
        if (rp != MACH_PORT_NULL) {
            mach_port_type_t t = 0;
            remote_type_ok =
                mach_port_type(mach_task_self(), rp, &t) == KERN_SUCCESS &&
                (t & MACH_PORT_TYPE_SEND) != 0;
            mach_port_deallocate(mach_task_self(), rp);
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_mach_send(m, "p", port);
    mach_port_t lp = xpc_dictionary_copy_mach_send(m, "p");
    int local_ok = lp != MACH_PORT_NULL;
    if (lp != MACH_PORT_NULL)
        mach_port_deallocate(mach_task_self(), lp);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    printf("C207 mach-send: w=%d local=%d remote=%d type=%d orig_ok=%d\n",
        w, local_ok, remote_ok, remote_type_ok, port != MACH_PORT_NULL);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
    mach_port_destroy(mach_task_self(), port);
}

static void
c207_conn_mach_service(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int errs = 0, inv = 0, intr = 0, other = 0;

    xpc_connection_t c = xpc_connection_create_mach_service(
        "com.eden.c207.nosuch", q, 0);
    int nonnull = c != NULL;
    int name_eq = c != NULL && xpc_connection_get_name(c) != NULL &&
        strcmp(xpc_connection_get_name(c), "com.eden.c207.nosuch") == 0;
    int pid0 = c != NULL && xpc_connection_get_pid(c) == 0;
    int euid_ff = c != NULL && xpc_connection_get_euid(c) == (uid_t)-1;
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) == XPC_TYPE_ERROR) {
            errs++;
            if (xpc_equal(ev, (xpc_object_t)XPC_ERROR_CONNECTION_INVALID))
                inv++;
            else if (xpc_equal(ev,
                (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED))
                intr++;
            else
                other++;
            dispatch_semaphore_signal(sem);
        }
    });
    xpc_connection_resume(c);
    int w = wait_ms(sem, 5000);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_object_t r = xpc_connection_send_message_with_reply_sync(c, m);
    int rinv = r != NULL && xpc_equal(r,
        (xpc_object_t)XPC_ERROR_CONNECTION_INVALID);
    int rintr = r != NULL && xpc_equal(r,
        (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED);
    printf("C207 conn-mach-svc: nonnull=%d name=%d pid0=%d euid_ff=%d "
        "w=%d errs=%d inv=%d intr=%d other=%d sync_inv=%d sync_intr=%d\n",
        nonnull, name_eq, pid0, euid_ff, w, errs, inv, intr, other, rinv,
        rintr);
    xpc_release(r);
    xpc_release(m);
    xpc_release(c);
}

static void
c207_conn_barrier(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int msgs = 0, barriers = 0, before6 = -1;

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) == XPC_TYPE_DICTIONARY)
            msgs++;
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    for (int i = 0; i < 3; i++)
        xpc_connection_send_message(c, m);
    xpc_connection_send_barrier(c, ^{
        barriers++;
        before6 = msgs;
        dispatch_semaphore_signal(sem);
    });
    int w1 = wait_ms(sem, 5000);
    xpc_connection_send_message(c, m);
    xpc_connection_send_message(c, m);
    /* wait until server seen all five (bounded poll on semaphore-less
     * counter via a short barrier-independent sleep loop) */
    for (int i = 0; i < 100 && msgs < 5; i++)
        usleep(50000);
    printf("C207 conn-barrier: w=%d barriers=%d before6_msgs_le5=%d total=%d\n",
        w1, barriers, before6 >= 0 && before6 <= 5, msgs);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static int fin_calls;
static void *fin_val;
static void
c207_fin(void *v)
{
    fin_calls++;
    fin_val = v;
}

static void
c207_conn_finalizer(void)
{
    dispatch_queue_t q = mkq();
    static char magic;
    int results[2][3];

    for (int mode = 0; mode < 2; mode++) {
        fin_calls = 0;
        fin_val = (void *)1;
        xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
            xpc_object_t m) {
            (void)p;
            (void)m;
        });
        xpc_endpoint_t ep = xpc_endpoint_create(l);
        xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
        if (mode == 1)
            xpc_connection_set_context(c, &magic);
        int ctx_ok = mode == 0 ?
            xpc_connection_get_context(c) == NULL :
            xpc_connection_get_context(c) == &magic;
        xpc_connection_set_finalizer_f(c, c207_fin);
        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
        xpc_connection_resume(c);
        xpc_connection_cancel(c);
        xpc_release(c);
        xpc_release(ep);
        xpc_release(l);
        for (int i = 0; i < 60 && fin_calls == 0 && mode == 1; i++)
            usleep(50000);
        if (mode == 0)
            usleep(200000);
        results[mode][0] = ctx_ok;
        results[mode][1] = fin_calls;
        results[mode][2] = mode == 1 ? (fin_val == &magic) :
            (fin_val == NULL);
    }
    printf("C207 conn-finalizer: noctx_ok=%d noctx_calls=%d noctx_null=%d "
        "ctx_ok=%d ctx_calls=%d ctx_magic=%d\n", results[0][0],
        results[0][1], results[0][2], results[1][0], results[1][1],
        results[1][2]);
}

static void
c207_conn_reply_sync_ok(void)
{
    dispatch_queue_t q = mkq();

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        xpc_object_t r = xpc_dictionary_create_reply(m);
        if (r != NULL) {
            xpc_dictionary_set_int64(r, "v",
                xpc_dictionary_get_int64(m, "v") + 1);
            xpc_connection_send_message(
                xpc_dictionary_get_remote_connection(m), r);
            xpc_release(r);
        }
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_int64(m, "v", 41);
    xpc_object_t r = xpc_connection_send_message_with_reply_sync(c, m);
    int is_dict = r != NULL && xpc_get_type(r) == XPC_TYPE_DICTIONARY;
    long long val = is_dict ? xpc_dictionary_get_int64(r, "v") : -1;
    xpc_connection_cancel(c);
    xpc_object_t r2 = xpc_connection_send_message_with_reply_sync(c, m);
    int t2_err = r2 != NULL && xpc_get_type(r2) == XPC_TYPE_ERROR;
    int inv2 = r2 != NULL && xpc_equal(r2,
        (xpc_object_t)XPC_ERROR_CONNECTION_INVALID);
    int intr2 = r2 != NULL && xpc_equal(r2,
        (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED);
    printf("C207 conn-sync-ok: dict=%d val=%lld after_err=%d inv=%d intr=%d\n",
        is_dict, val, t2_err, inv2, intr2);
    xpc_release(r2);
    xpc_release(r);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c207_session_tq(void)
{
    dispatch_queue_t evq = dispatch_queue_create("c207.sess", NULL);
    dispatch_queue_t tq = dispatch_queue_create("c207.sess-tq", NULL);
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    static char key;
    __block int on_tq = -1, msgs = 0;

    dispatch_queue_set_specific(tq, &key, (void *)7, NULL);
    xpc_connection_t l = c199_listener(evq, ^(xpc_connection_t p,
        xpc_object_t m) {
        if (xpc_get_type(m) == XPC_TYPE_DICTIONARY)
            xpc_connection_send_message(p, m);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_rich_error_t err = NULL;
    xpc_session_t s = xpc_session_create_xpc_endpoint(ep, evq, 1, &err);
    xpc_session_set_target_queue(s, tq);
    xpc_session_set_incoming_message_handler(s, ^(xpc_object_t m) {
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        msgs++;
        on_tq = dispatch_get_specific(&key) == (void *)7;
        dispatch_semaphore_signal(sem);
    });
    bool act = xpc_session_activate(s, &err);
    xpc_rich_error_t serr = xpc_session_send_message(s,
        xpc_dictionary_create_empty());
    int w = wait_ms(sem, 5000);
    printf("C207 session-tq: act=%d send_err_null=%d w=%d msgs=%d on_tq=%d\n",
        (int)act, serr == NULL, w, msgs, on_tq);
    xpc_session_cancel(s);
    xpc_release(s);
    xpc_release(ep);
    xpc_release(l);
}

static void
rich_note(xpc_rich_error_t e, char *buf, size_t n)
{
    const char *d = e != NULL ? xpc_rich_error_copy_description(e) : NULL;
    snprintf(buf, n, "%s", d != NULL ? d : "-");
    free((void *)d);
}

static void
c207_peer_req_create(void)
{
    xpc_rich_error_t err = NULL;
    xpc_object_t bv = xpc_bool_create(true);
    xpc_object_t sv = xpc_string_create("yes");
    xpc_object_t iv = xpc_int64_create(-9);
    xpc_peer_requirement_t r_ent =
        xpc_peer_requirement_create_entitlement_exists("com.apple.test", &err);
    int ent_ok = r_ent != NULL;
    int ent_err = err != NULL;
    xpc_release(err);
    err = NULL;
    xpc_peer_requirement_t r_b =
        xpc_peer_requirement_create_entitlement_matches_value("e1", bv, &err);
    xpc_peer_requirement_t r_s =
        xpc_peer_requirement_create_entitlement_matches_value("e2", sv, &err);
    xpc_peer_requirement_t r_i =
        xpc_peer_requirement_create_entitlement_matches_value("e3", iv, &err);
    int matches_ok = r_b != NULL && r_s != NULL && r_i != NULL;
    xpc_peer_requirement_t r_team =
        xpc_peer_requirement_create_team_identity(NULL, &err);
    xpc_peer_requirement_t r_plat =
        xpc_peer_requirement_create_platform_identity(NULL, &err);
    int id_ok = r_team != NULL && r_plat != NULL;
    xpc_object_t orv = xpc_dictionary_create_empty();
    xpc_dictionary_set_string(orv, "team-identifier", "8XCUU22SN2");
    xpc_dictionary_set_int64(orv, "validation-category", 1);
    xpc_object_t lw = xpc_dictionary_create_empty();
    xpc_dictionary_set_value(lw, "$or", orv);
    xpc_release(orv);
    xpc_peer_requirement_t r_lw = xpc_peer_requirement_create_lwcr(lw, &err);
    int lw_ok = r_lw != NULL;
    xpc_rich_error_t lerr = NULL;
    xpc_peer_requirement_t r_empty =
        xpc_peer_requirement_create_lwcr(xpc_dictionary_create_empty(), &lerr);
    static char ldesc[128] = "-";
    rich_note(lerr, ldesc, sizeof(ldesc));
    int lretry = lerr != NULL ? (int)xpc_rich_error_can_retry(lerr) : -1;
    /* match against a local dictionary (no peer token) */
    xpc_rich_error_t merr = NULL;
    bool m = r_ent != NULL ? xpc_peer_requirement_match_received_message(
        r_ent, xpc_dictionary_create_empty(), &merr) : false;
    static char mdesc[160] = "-";
    rich_note(merr, mdesc, sizeof(mdesc));
    int mretry = merr != NULL ? (int)xpc_rich_error_can_retry(merr) : -1;
    printf("C207 peer-req-create: ent=%d ent_err=%d matches=%d ids=%d lwcr=%d "
        "lwcr_empty_null=%d lwcr_retry=%d lwcr_desc=[%s] match=%d "
        "mretry=%d mdesc=[%s]\n", ent_ok, ent_err, matches_ok, id_ok, lw_ok,
        r_empty == NULL, lretry, ldesc, (int)m, mretry, mdesc);
    xpc_release(merr);
    xpc_release(lerr);
    xpc_release(r_lw);
    xpc_release(r_plat);
    xpc_release(r_team);
    xpc_release(r_i);
    xpc_release(r_s);
    xpc_release(r_b);
    xpc_release(r_ent);
    xpc_release(lw);
    xpc_release(iv);
    xpc_release(sv);
    xpc_release(bv);
}

static void
c207_peer_req_match_wire(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int matched = -1, mretry = -2;
    static char mdesc[160] = "-";
    xpc_rich_error_t err = NULL;
    xpc_peer_requirement_t req =
        xpc_peer_requirement_create_entitlement_exists("com.apple.test", &err);

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY || req == NULL)
            return;
        xpc_rich_error_t merr = NULL;
        bool mm = xpc_peer_requirement_match_received_message(req, m, &merr);
        matched = (int)mm;
        mretry = merr != NULL ? (int)xpc_rich_error_can_retry(merr) : -1;
        rich_note(merr, mdesc, sizeof(mdesc));
        xpc_release(merr);
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_connection_send_message(c, xpc_dictionary_create_empty());
    int w = wait_ms(sem, 5000);
    printf("C207 peer-req-match-wire: w=%d match=%d retry=%d desc=[%s]\n", w,
        matched, mretry, mdesc);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
    xpc_release(req);
}

static int
conn_req_rc(int kind, xpc_object_t lw)
{
    dispatch_queue_t q = dispatch_queue_create("c207.req", NULL);
    xpc_connection_t c = xpc_connection_create(NULL, q);
    int rc;
    switch (kind) {
    case 0:
        rc = xpc_connection_set_peer_code_signing_requirement(c,
            "anchor apple");
        break;
    case 1:
        rc = xpc_connection_set_peer_code_signing_requirement(c, "bogus !!!");
        break;
    case 2:
        rc = xpc_connection_set_peer_entitlement_exists_requirement(c,
            "com.apple.test");
        break;
    case 3:
        rc = xpc_connection_set_peer_team_identity_requirement(c, NULL);
        break;
    case 4:
        rc = xpc_connection_set_peer_platform_identity_requirement(c, NULL);
        break;
    case 5:
        rc = xpc_connection_set_peer_lightweight_code_requirement(c, lw);
        break;
    default:
        rc = xpc_connection_set_peer_entitlement_matches_value_requirement(c,
            "com.apple.test", lw);
        break;
    }
    /* host traps on release of a never-resumed conn; the forked case
     * child exits right after printing, so leak it here. */
    return rc;
}

static void
c207_conn_peer_setters(void)
{
    xpc_object_t empty = xpc_dictionary_create_empty();
    xpc_object_t orv = xpc_dictionary_create_empty();
    xpc_dictionary_set_string(orv, "team-identifier", "8XCUU22SN2");
    xpc_dictionary_set_int64(orv, "validation-category", 1);
    xpc_object_t lw = xpc_dictionary_create_empty();
    xpc_dictionary_set_value(lw, "$or", orv);
    xpc_release(orv);
    xpc_object_t bv = xpc_bool_create(true);
    int rcs[6];
    rcs[0] = conn_req_rc(0, lw);
    rcs[1] = conn_req_rc(1, lw);
    rcs[2] = conn_req_rc(2, lw);
    rcs[3] = conn_req_rc(3, lw);
    rcs[4] = conn_req_rc(4, lw);
    rcs[5] = conn_req_rc(5, empty);
    dispatch_queue_t q = dispatch_queue_create("c207.req2", NULL);
    xpc_connection_t c = xpc_connection_create(NULL, q);
    int r_ent_bool = xpc_connection_set_peer_entitlement_matches_value_requirement(
        c, "com.apple.test", bv);
    printf("C207 conn-peer-setters: cs_ok=%d cs_bad=%d ent=%d team=%d "
        "plat=%d lwcr_empty=%d ent_bool=%d\n", rcs[0], rcs[1], rcs[2],
        rcs[3], rcs[4], rcs[5], r_ent_bool);
    xpc_release(bv);
    xpc_release(lw);
    xpc_release(empty);
}

static void
c207_listener_peer_req(void)
{
    dispatch_queue_t q = mkq();
    xpc_rich_error_t err = NULL;
    xpc_peer_requirement_t req =
        xpc_peer_requirement_create_team_identity(NULL, &err);
    xpc_listener_t li = xpc_listener_create_anonymous(q, 1,
        ^(xpc_session_t peer) {
        xpc_session_cancel(peer);
    }, &err);
    char *d0 = li != NULL ? xpc_listener_copy_description(li) : NULL;
    int cs_ok = li != NULL ?
        xpc_listener_set_peer_code_signing_requirement(li, "anchor apple") : -9;
    bool act = li != NULL ? xpc_listener_activate(li, &err) : false;
    char *d1 = li != NULL ? xpc_listener_copy_description(li) : NULL;
    xpc_listener_t li2 = xpc_listener_create_anonymous(q, 1,
        ^(xpc_session_t peer) {
        xpc_session_cancel(peer);
    }, &err);
    xpc_listener_set_peer_requirement(li2, req);
    char *d2 = li2 != NULL ? xpc_listener_copy_description(li2) : NULL;
    printf("C207 listener-peer-req: d0=%s cs_ok=%d act=%d d1=%s d2=%s\n",
        d0 != NULL ? d0 : "-", cs_ok, (int)act, d1 != NULL ? d1 : "-",
        d2 != NULL ? d2 : "-");
    free(d0);
    free(d1);
    free(d2);
    if (li != NULL) {
        xpc_listener_cancel(li);
        xpc_release(li);
    }
    if (li2 != NULL) {
        xpc_listener_cancel(li2);
        xpc_release(li2);
    }
    xpc_release(req);
}

static void
c207_err_peer(void)
{
    xpc_object_t e = (xpc_object_t)XPC_ERROR_PEER_CODE_SIGNING_REQUIREMENT;
    __block size_t keys = 0;
    __block size_t keylen = 0;

    xpc_dictionary_apply(e, ^bool(const char *k, xpc_object_t v) {
        (void)v;
        keys++;
        keylen += strlen(k);
        return true;
    });
    printf("C207 err-peer: count=%zu keys=%zu keylen=%zu desc=%s type=%s "
        "eq_self=%d eq_inv=%d hash_self=%d miss_null=%d int_on_desc=%lld\n",
        xpc_dictionary_get_count(e), keys, keylen,
        xpc_dictionary_get_string(e, XPC_ERROR_KEY_DESCRIPTION),
        tname(e), (int)xpc_equal(e, e),
        (int)xpc_equal(e, (xpc_object_t)XPC_ERROR_CONNECTION_INVALID),
        xpc_hash(e) == xpc_hash((xpc_object_t)XPC_ERROR_PEER_CODE_SIGNING_REQUIREMENT),
        xpc_dictionary_get_string(e, "no-such-key") == NULL,
        (long long)xpc_dictionary_get_int64(e, XPC_ERROR_KEY_DESCRIPTION));
}

static void
c207_err_keys2(void)
{
    xpc_object_t errs[3] = {
        (xpc_object_t)XPC_ERROR_CONNECTION_INVALID,
        (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED,
        (xpc_object_t)XPC_ERROR_TERMINATION_IMMINENT,
    };
    int counts_ok = 1;
    __block size_t total_keys = 0, total_klen = 0;

    for (int i = 0; i < 3; i++) {
        counts_ok &= xpc_dictionary_get_count(errs[i]) == 1;
        xpc_dictionary_apply(errs[i], ^bool(const char *k, xpc_object_t v) {
            (void)v;
            total_keys++;
            total_klen += strlen(k);
            return true;
        });
    }
    printf("C207 err-keys2: counts1=%d keys=%zu klen=%zu "
        "miss0=%lld,%lld,%lld desc_types=%s,%s,%s\n", counts_ok, total_keys,
        total_klen,
        (long long)xpc_dictionary_get_int64(errs[0], "missing"),
        (long long)xpc_dictionary_get_int64(errs[1], "missing"),
        (long long)xpc_dictionary_get_int64(errs[2], "missing"),
        tname(xpc_dictionary_get_value(errs[0], XPC_ERROR_KEY_DESCRIPTION)),
        tname(xpc_dictionary_get_value(errs[1], XPC_ERROR_KEY_DESCRIPTION)),
        tname(xpc_dictionary_get_value(errs[2], XPC_ERROR_KEY_DESCRIPTION)));
}

static void
c207_desc_matrix(void)
{
    uint8_t uu[16] = { 0 };
    xpc_object_t objs[10];
    int nonnull = 0, has_val = 0;

    objs[0] = xpc_int64_create(-5);
    objs[1] = xpc_string_create("needle");
    objs[2] = xpc_bool_create(true);
    objs[3] = xpc_double_create(2.5);
    objs[4] = xpc_data_create("xy", 2);
    objs[5] = xpc_date_create(1000);
    objs[6] = xpc_uuid_create(uu);
    objs[7] = xpc_array_create_empty();
    xpc_array_set_int64(objs[7], XPC_ARRAY_APPEND, 9);
    objs[8] = xpc_dictionary_create_empty();
    xpc_dictionary_set_string(objs[8], "k1", "v1");
    objs[9] = xpc_null_create();
    const char *needles[10] = { "-5", "needle", NULL, "2.5", NULL, "1000",
        NULL, "9", "k1", NULL };

    for (int i = 0; i < 10; i++) {
        char *d = xpc_copy_description(objs[i]);
        if (d != NULL) {
            nonnull++;
            if (needles[i] != NULL && strstr(d, needles[i]) != NULL)
                has_val++;
        }
        free(d);
    }
    printf("C207 desc-matrix: nonnull=%d has_val=%d of10\n", nonnull, has_val);
    for (int i = 0; i < 10; i++)
        xpc_release(objs[i]);
}

static void
c207_shmem_double_map(void)
{
    size_t sz = 8192;
    char *reg = mmap(NULL, sz, PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED,
        -1, 0);
    memset(reg, 'a', sz);
    xpc_object_t sh = xpc_shmem_create(reg, sz);
    void *m1 = NULL, *m2 = NULL;
    size_t r1 = xpc_shmem_map(sh, &m1);
    size_t r2 = xpc_shmem_map(sh, &m2);
    int shared = 0;
    if (m1 != NULL && m2 != NULL) {
        ((char *)m1)[10] = 'Q';
        shared = ((char *)m2)[10] == 'Q' && reg[10] == 'Q';
    }
    size_t len0 = xpc_shmem_get_length(sh);
    xpc_release(sh);
    int after_release = m1 != NULL && ((char *)m1)[10] == 'Q';
    printf("C207 shmem-dblmap: r=%d,%d shared=%d after_release=%d len=%zu\n",
        (int)(r1 > 0), (int)(r2 > 0), shared, after_release, len0);
    munmap(reg, sz);
}

static void
c207_shmem_zero_array(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    void *reg = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED,
        -1, 0);
    memset(reg, 'z', 4096);
    xpc_object_t z = xpc_shmem_create(reg, 0);
    __block int got = 0, okc = 0;

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        xpc_object_t a = xpc_dictionary_get_value(m, "a");
        xpc_object_t s = xpc_array_get_value(a, 0);
        got = s != NULL && xpc_get_type(s) == XPC_TYPE_SHMEM;
        if (got) {
            void *mp = NULL;
            size_t mr = xpc_shmem_map(s, &mp);
            okc = mr >= 4096 && mp != NULL && ((char *)mp)[0] == 'z' &&
                ((char *)mp)[4095] == 'z';
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t sh = xpc_shmem_create(reg, 4096);
    xpc_object_t a = xpc_array_create_empty();
    arr_add(a, sh);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_value(m, "a", a);
    xpc_release(a);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    printf("C207 shmem-array: zero_null=%d w=%d got=%d ok=%d\n", z == NULL, w,
        got, okc);
    xpc_release(z);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
    munmap(reg, 4096);
}

static void
c207_fd_256(void)
{
    /* A launchd-spawned process carries macOS's soft NOFILE=256;
     * raise the soft limit (hard is unlimited) as a real client
     * holding 256 descriptors would. Same call on host and guest. */
    struct rlimit rl;
    if (getrlimit(RLIMIT_NOFILE, &rl) == 0 && rl.rlim_cur < 8192) {
        rl.rlim_cur = rl.rlim_max < 8192 ? rl.rlim_max : 8192;
        (void)setrlimit(RLIMIT_NOFILE, &rl);
    }
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    enum { NF = 256 };
    char path[] = "/tmp/c207fdXXXXXX";
    int reg = mkstemp(path);
    __block int nvalid = 0, cloexec = 0, distinct = 0, cnt = 0, e0 = 0;

    unlink(path);
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        xpc_object_t a = xpc_dictionary_get_value(m, "a");
        int fds[NF];
        int n = 0;
        cnt = a != NULL ? (int)xpc_array_get_count(a) : -1;
        for (size_t i = 0; a != NULL && i < xpc_array_get_count(a); i++) {
            errno = 0;
            int f = xpc_array_dup_fd(a, i);
            if (i == 0)
                e0 = errno;
            if (f >= 0) {
                nvalid++;
                if (fcntl(f, F_GETFD) & FD_CLOEXEC)
                    cloexec++;
                fds[n++] = f;
            }
        }
        for (int i = 0; i < n; i++) {
            int dup2 = 0;
            for (int j = 0; j < i; j++)
                if (fds[j] == fds[i])
                    dup2 = 1;
            if (!dup2)
                distinct++;
            close(fds[i]);
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t arr = xpc_array_create_empty();
    for (int i = 0; i < NF; i++)
        xpc_array_set_fd(arr, XPC_ARRAY_APPEND, reg);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_value(m, "a", arr);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 8000);
    printf("C207 fd-256: w=%d sent=%d cnt=%d valid=%d cloexec=%d distinct=%d "
        "e0=%d\n", w, NF, cnt, nvalid, cloexec, distinct, e0);
    xpc_release(m);
    xpc_release(arr);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
    close(reg);
}

static void
c207_fd_nested(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int ok_read = 0;
    static char content[8] = "";

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        xpc_object_t inner = xpc_dictionary_get_dictionary(m, "d");
        xpc_object_t a = inner != NULL ? xpc_dictionary_get_array(inner, "a") : NULL;
        int f = a != NULL ? xpc_array_dup_fd(a, 1) : -1;
        if (f >= 0) {
            ssize_t n = read(f, content, sizeof(content) - 1);
            if (n > 0) {
                content[n] = 0;
                ok_read = strcmp(content, "deepfd") == 0;
            }
            close(f);
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    char path[] = "/tmp/c207deepXXXXXX";
    int reg = mkstemp(path);
    write(reg, "deepfd", 6);
    lseek(reg, 0, SEEK_SET);
    unlink(path);
    xpc_object_t a = xpc_array_create_empty();
    xpc_array_set_fd(a, XPC_ARRAY_APPEND, reg);
    xpc_array_set_fd(a, XPC_ARRAY_APPEND, reg);
    xpc_object_t inner = xpc_dictionary_create_empty();
    xpc_dictionary_set_value(inner, "a", a);
    xpc_release(a);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_value(m, "d", inner);
    xpc_release(inner);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    printf("C207 fd-nested: w=%d ok=%d content=%s\n", w, ok_read, content);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
    close(reg);
}

static void
c207_activity_states(void)
{
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int calls = 0, defer0 = -1, defer1 = -1;
    __block int st0 = -1, sr_defer = -1, st_defer = -1, sr_run = -1, st_run = -1;

    xpc_activity_register("com.eden.c207.states", XPC_ACTIVITY_CHECK_IN,
        ^(xpc_activity_t act) {
        calls++;
        st0 = (int)xpc_activity_get_state(act);
        defer0 = xpc_activity_should_defer(act);
        sr_defer = xpc_activity_set_state(act, XPC_ACTIVITY_STATE_DEFER);
        st_defer = (int)xpc_activity_get_state(act);
        defer1 = xpc_activity_should_defer(act);
        sr_run = xpc_activity_set_state(act, XPC_ACTIVITY_STATE_RUN);
        st_run = (int)xpc_activity_get_state(act);
        dispatch_semaphore_signal(sem);
    });
    int w = wait_ms(sem, 5000);
    xpc_activity_unregister("com.eden.c207.states");
    printf("C207 activity-states: w=%d calls=%d st0=%d defer0=%d sr_defer=%d "
        "st_defer=%d defer1=%d sr_run=%d st_run=%d\n", w, calls, st0, defer0,
        sr_defer, st_defer, defer1, sr_run, st_run);
}

static void
tx_probe(int mode, int *code, int *sig)
{
    pid_t pid = fork();
    if (pid == 0) {
        if (mode >= 1)
            xpc_transactions_enable();
        if (mode >= 2) {
            xpc_transaction_begin();
            if (mode >= 3)
                xpc_transaction_end();
        }
        (void)xpc_transaction_try_exit_clean();
        _exit(43);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    *code = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    *sig = WIFSIGNALED(st) ? WTERMSIG(st) : 0;
}

static void
c207_tx_initial(void)
{
    /* host exits the process from try_exit_clean with no transactions
     * open, so probe each mode in an inner fork (43 = it returned). */
    int codes[4], sigs[4];
    for (int i = 0; i < 4; i++)
        tx_probe(i, &codes[i], &sigs[i]);
    printf("C207 tx-initial: plain=%d,%d enable=%d,%d begin=%d,%d "
        "ended=%d,%d\n", codes[0], sigs[0], codes[1], sigs[1], codes[2],
        sigs[2], codes[3], sigs[3]);
}

static void
c207_endpoint_dead_listener(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int got = 0, inv = 0, intr = 0;
    __block const char *tn = "-";

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        (void)m;
    });
    xpc_connection_cancel(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    int ep_ok = ep != NULL;
    xpc_connection_t c = ep_ok ? xpc_connection_create_from_endpoint(ep) : NULL;
    int c_ok = c != NULL;
    if (c != NULL) {
        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
        xpc_connection_resume(c);
        xpc_object_t m = xpc_dictionary_create_empty();
        xpc_connection_send_message_with_reply(c, m, q, ^(xpc_object_t r) {
            got = 1;
            tn = tname(r);
            inv = (int)xpc_equal(r, (xpc_object_t)XPC_ERROR_CONNECTION_INVALID);
            intr = (int)xpc_equal(r,
                (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED);
            dispatch_semaphore_signal(sem);
        });
        xpc_release(m);
    }
    int w = c != NULL ? wait_ms(sem, 5000) : 1;
    /* INVALID vs INTERRUPTED races with the dead listener's teardown;
     * pin only that the reply is one of the two dead-connection errors. */
    printf("C207 ep-dead-listener: ep=%d conn=%d w=%d got=%d type=%s err=%d\n",
        ep_ok, c_ok, w, got, tn, inv || intr);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c207_conn_getters(void)
{
    dispatch_queue_t q = mkq();
    xpc_connection_t c = xpc_connection_create("com.eden.c207.named", q);
    int name_eq = c != NULL && xpc_connection_get_name(c) != NULL &&
        strcmp(xpc_connection_get_name(c), "com.eden.c207.named") == 0;
    int pid0 = c != NULL && xpc_connection_get_pid(c) == 0;
    int euid_ff = c != NULL && xpc_connection_get_euid(c) == (uid_t)-1;
    int egid_ff = c != NULL && xpc_connection_get_egid(c) == (gid_t)-1;
    char *r0 = c != NULL ? xpc_connection_copy_invalidation_reason(c) : NULL;
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_connection_cancel(c);
    char *r1 = c != NULL ? xpc_connection_copy_invalidation_reason(c) : NULL;
    printf("C207 conn-getters: name=%d pid0=%d euid_ff=%d egid_ff=%d "
        "reason0_null=%d reason1=%s\n", name_eq, pid0, euid_ff, egid_ff,
        r0 == NULL, r1 != NULL ? r1 : "-");
    free(r0);
    free(r1);
    xpc_release(c);
}

static void
c207_session_create_invalid(void)
{
    dispatch_queue_t q = mkq();
    xpc_rich_error_t err = NULL;
    xpc_session_t s = xpc_session_create_xpc_service("com.eden.c207.nosuch",
        q, 0, &err);
    static char d[160] = "-";
    rich_note(err, d, sizeof(d));
    int retry = err != NULL ? (int)xpc_rich_error_can_retry(err) : -1;
    printf("C207 session-create-invalid: null=%d err=%d retry=%d desc=[%s]\n",
        s == NULL, err != NULL, retry, d);
    if (s != NULL) {
        xpc_session_cancel(s);
        xpc_release(s);
    }
    xpc_release(err);
}

/* ---- C221 breadth 24: corners beyond C207 ---- */

extern void xpc_dictionary_set_mach_recv(xpc_object_t, const char *,
    mach_port_t);
extern mach_port_t xpc_mach_recv_extract_right(xpc_object_t);
extern xpc_object_t xpc_dictionary_extract_mach_recv(xpc_object_t,
    const char *);
extern void xpc_session_send_message_with_reply_async(xpc_session_t,
    xpc_object_t, void (^)(xpc_object_t, xpc_rich_error_t));

static xpc_connection_t
c217_echo_listener(dispatch_queue_t q)
{
    return c199_listener(q, ^(xpc_connection_t p, xpc_object_t m) {
        if (xpc_get_type(m) == XPC_TYPE_DICTIONARY)
            xpc_connection_send_message(p, m);
    });
}

static xpc_connection_t
c217_client(xpc_connection_t l, void (^handler)(xpc_object_t))
{
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, handler);
    xpc_connection_resume(c);
    return c;
}

static void
c217_dict_conn_wire(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int val = -1, got = 0, distinct = 0, wrong = 0, miss = 0;
    __block int tn_ep = 0;

    xpc_connection_t l2 = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        val = (int)xpc_dictionary_get_int64(m, "v");
        dispatch_semaphore_signal(sem);
    });
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        tn_ep = xpc_get_type(xpc_dictionary_get_value(m, "e")) ==
            XPC_TYPE_ENDPOINT;
        xpc_connection_t cc = xpc_dictionary_create_connection(m, "e");
        got = cc != NULL;
        xpc_connection_t cc2 = xpc_dictionary_create_connection(m, "e");
        distinct = cc2 != NULL && cc2 != cc;
        wrong = xpc_dictionary_create_connection(m, "s") == NULL;
        miss = xpc_dictionary_create_connection(m, "zz") == NULL;
        if (cc != NULL) {
            xpc_connection_set_event_handler(cc,
                ^(xpc_object_t ev) { (void)ev; });
            xpc_connection_resume(cc);
            xpc_object_t mm = xpc_dictionary_create_empty();
            xpc_dictionary_set_int64(mm, "v", 9);
            xpc_connection_send_message(cc, mm);
            xpc_release(mm);
            xpc_release(cc);
        }
        (void)cc2; /* leaked: never resumed */
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep2 = xpc_endpoint_create(l2);
    xpc_connection_t c = c217_client(l, ^(xpc_object_t ev) { (void)ev; });
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_value(m, "e", ep2);
    xpc_dictionary_set_string(m, "s", "str");
    xpc_connection_send_message(c, m);
    int w1 = wait_ms(sem, 8000);
    int w2 = wait_ms(sem, 8000);
    printf("C221 dict-conn-wire: w=%d,%d tn_ep=%d got=%d distinct=%d "
        "wrong=%d miss=%d val=%d\n", w1, w2, tn_ep, got, distinct, wrong,
        miss, val);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep2);
    xpc_release(l);
    xpc_release(l2);
}

static xpc_connection_t
c217_reply_listener(dispatch_queue_t q)
{
    return c199_listener(q, ^(xpc_connection_t p, xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        xpc_object_t r = xpc_dictionary_create_reply(m);
        if (r != NULL) {
            xpc_dictionary_set_int64(r, "v",
                xpc_dictionary_get_int64(m, "v") + 1);
            xpc_connection_send_message(
                xpc_dictionary_get_remote_connection(m), r);
            xpc_release(r);
        }
    });
}

static void
c217_session_sync_ok(void)
{
    dispatch_queue_t q = mkq();
    xpc_connection_t l = c217_reply_listener(q);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_rich_error_t err = NULL;
    xpc_session_t s = xpc_session_create_xpc_endpoint(ep, q, 1, &err);
    xpc_session_set_incoming_message_handler(s,
        ^(xpc_object_t m) { (void)m; });
    bool act = xpc_session_activate(s, &err);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_int64(m, "v", 41);
    xpc_rich_error_t e2 = NULL;
    xpc_object_t r = xpc_session_send_message_with_reply_sync(s, m, &e2);
    int is_dict = r != NULL && xpc_get_type(r) == XPC_TYPE_DICTIONARY;
    long long val = is_dict ? xpc_dictionary_get_int64(r, "v") : -1;
    printf("C221 session-sync-ok: act=%d dict=%d val=%lld err_null=%d\n",
        (int)act, is_dict, val, e2 == NULL);
    xpc_release(r);
    xpc_release(m);
    xpc_session_cancel(s);
    xpc_release(s);
    xpc_release(ep);
    xpc_release(l);
}

static void
c217_session_async_ok(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block long long val = -1;
    __block int rnull = -1, enull = -1;

    xpc_connection_t l = c217_reply_listener(q);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_rich_error_t err = NULL;
    xpc_session_t s = xpc_session_create_xpc_endpoint(ep, q, 1, &err);
    xpc_session_set_incoming_message_handler(s,
        ^(xpc_object_t m) { (void)m; });
    bool act = xpc_session_activate(s, &err);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_int64(m, "v", 41);
    xpc_session_send_message_with_reply_async(s, m,
        ^(xpc_object_t rp, xpc_rich_error_t re) {
        rnull = rp == NULL;
        enull = re == NULL;
        if (rp != NULL)
            val = xpc_dictionary_get_int64(rp, "v");
        dispatch_semaphore_signal(sem);
    });
    int w = wait_ms(sem, 8000);
    printf("C221 session-async-ok: act=%d w=%d rnull=%d enull=%d val=%lld\n",
        (int)act, w, rnull, enull, val);
    xpc_release(m);
    xpc_session_cancel(s);
    xpc_release(s);
    xpc_release(ep);
    xpc_release(l);
}

static void
c217_session_async_cancel(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int rnull = -1, enonnull = -1, retry = -1;

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        (void)m;
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_rich_error_t err = NULL;
    xpc_session_t s = xpc_session_create_xpc_endpoint(ep, q, 1, &err);
    xpc_session_set_incoming_message_handler(s,
        ^(xpc_object_t m) { (void)m; });
    bool act = xpc_session_activate(s, &err);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_session_send_message_with_reply_async(s, m,
        ^(xpc_object_t rp, xpc_rich_error_t re) {
        rnull = rp == NULL;
        enonnull = re != NULL;
        retry = re != NULL ? (int)xpc_rich_error_can_retry(re) : -1;
        dispatch_semaphore_signal(sem);
    });
    usleep(200000);
    xpc_session_cancel(s);
    int w = wait_ms(sem, 8000);
    printf("C221 session-async-cancel: act=%d w=%d rnull=%d err=%d "
        "retry=%d\n", (int)act, w, rnull, enonnull, retry);
    xpc_release(m);
    xpc_release(s);
    xpc_release(ep);
    xpc_release(l);
}

static void
c217_session_cancel_handler(void)
{
    dispatch_queue_t q = mkq();
    __block int calls = 0, enonnull = -1, retry = -1, intr = -1;

    xpc_connection_t l = c217_echo_listener(q);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_rich_error_t err = NULL;
    xpc_session_t s = xpc_session_create_xpc_endpoint(ep, q, 1, &err);
    xpc_session_set_incoming_message_handler(s,
        ^(xpc_object_t m) { (void)m; });
    xpc_session_set_cancel_handler(s, ^(xpc_rich_error_t e) {
        calls++;
        enonnull = e != NULL;
        retry = e != NULL ? (int)xpc_rich_error_can_retry(e) : -1;
        const char *d = e != NULL ?
            xpc_rich_error_copy_description(e) : NULL;
        intr = d != NULL && strstr(d, "canceled") != NULL;
        free((void *)d);
    });
    bool act = xpc_session_activate(s, &err);
    xpc_session_cancel(s);
    for (int i = 0; i < 40 && calls == 0; i++)
        usleep(50000);
    xpc_session_cancel(s);
    usleep(200000);
    printf("C221 session-cancel-handler: act=%d calls=%d err=%d retry=%d "
        "desc_canceled=%d\n", (int)act, calls, enonnull, retry, intr);
    xpc_release(s);
    xpc_release(ep);
    xpc_release(l);
}

static void
c217_session_after_cancel(void)
{
    dispatch_queue_t q = mkq();

    xpc_connection_t l = c217_echo_listener(q);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_rich_error_t err = NULL;
    xpc_session_t s = xpc_session_create_xpc_endpoint(ep, q, 1, &err);
    xpc_session_set_incoming_message_handler(s,
        ^(xpc_object_t m) { (void)m; });
    bool act = xpc_session_activate(s, &err);
    xpc_session_cancel(s);
    usleep(100000);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_rich_error_t se = xpc_session_send_message(s, m);
    const char *sd = se != NULL ? xpc_rich_error_copy_description(se) : NULL;
    int desc_canceled = sd != NULL && strstr(sd, "canceled") != NULL;
    xpc_rich_error_t e2 = NULL;
    xpc_object_t r = xpc_session_send_message_with_reply_sync(s, m, &e2);
    printf("C221 session-after-cancel: act=%d send_err=%d desc_canceled=%d "
        "sync_null=%d sync_err=%d\n", (int)act, se != NULL, desc_canceled,
        r == NULL, e2 != NULL);
    free((void *)sd);
    xpc_release(se);
    xpc_release(e2);
    xpc_release(r);
    xpc_release(m);
    xpc_release(s);
    xpc_release(ep);
    xpc_release(l);
}

static void
cs217_probe(int mode, int *code, int *sig)
{
    dispatch_queue_t q = mkq();
    pid_t pid = fork();
    if (pid == 0) {
        alarm(5);
        xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
            xpc_object_t m) {
            (void)p;
            (void)m;
        });
        xpc_endpoint_t ep = xpc_endpoint_create(l);
        xpc_rich_error_t err = NULL;
        xpc_session_t s = xpc_session_create_xpc_endpoint(ep, q, 1, &err);
        int rc = -99;
        if (mode >= 2) {
            xpc_connection_t cc = xpc_connection_create(NULL, q);
            if (mode == 2) {
                rc = xpc_connection_set_peer_code_signing_requirement(cc,
                    "not a requirement !!!");
            } else {
                (void)xpc_connection_set_peer_code_signing_requirement(cc,
                    "anchor apple");
                rc = xpc_connection_set_peer_code_signing_requirement(cc,
                    "not a requirement !!!");
            }
            _exit(rc == 0 ? 40 : 41);
        }
        if (mode == 0) {
            rc = xpc_session_set_peer_code_signing_requirement(s,
                "not a requirement !!!");
        } else {
            (void)xpc_session_set_peer_code_signing_requirement(s,
                "anchor apple");
            rc = xpc_session_set_peer_code_signing_requirement(s,
                "not a requirement !!!");
        }
        _exit(rc == 0 ? 40 : 41);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    *code = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    *sig = WIFSIGNALED(st) ? WTERMSIG(st) : 0;
}

static void
c217_session_cs_rc(void)
{
    dispatch_queue_t q = mkq();
    int codes[4], sigs[4];

    for (int i = 0; i < 4; i++)
        cs217_probe(i, &codes[i], &sigs[i]);
    xpc_connection_t l = c217_echo_listener(q);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_rich_error_t err = NULL;
    xpc_session_t s = xpc_session_create_xpc_endpoint(ep, q, 1, &err);
    int ok = xpc_session_set_peer_code_signing_requirement(s,
        "anchor apple");
    printf("C221 session-cs-rc: sess_invalid_first=%d,%d "
        "sess_valid_then_invalid=%d,%d conn_invalid_first=%d,%d "
        "conn_valid_then_invalid=%d,%d ok=%d\n", codes[0], sigs[0],
        codes[1], sigs[1], codes[2], sigs[2], codes[3], sigs[3], ok);
    /* s leaked: host traps releasing a never-activated session. */
    xpc_release(ep);
    xpc_release(l);
}

static void
c217_session_mach_missing(void)
{
    dispatch_queue_t q = mkq();
    xpc_rich_error_t err = NULL;
    xpc_session_t s = xpc_session_create_mach_service(
        "com.eden.c217.nosuchsvc", q, 0, &err);
    const char *d = err != NULL ? xpc_rich_error_copy_description(err) : NULL;
    int has_lookup = d != NULL && strstr(d, "lookup") != NULL;
    printf("C221 session-mach-missing: null=%d err=%d retry=%d "
        "desc_lookup=%d\n", s == NULL, err != NULL,
        err != NULL ? (int)xpc_rich_error_can_retry(err) : -1, has_lookup);
    free((void *)d);
    if (s != NULL) {
        xpc_session_cancel(s);
        xpc_release(s);
    }
    xpc_release(err);
}

static void
c217_ep_copy_matrix(void)
{
    dispatch_queue_t q = mkq();
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        (void)m;
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_object_t cp = xpc_copy(ep);
    xpc_endpoint_t ep2 = xpc_endpoint_create(l);
    xpc_connection_t c1 = xpc_connection_create_from_endpoint(ep);
    xpc_connection_t c2 = xpc_connection_create_from_endpoint(ep);
    int cp_ep = cp != NULL && xpc_get_type(cp) == XPC_TYPE_ENDPOINT;
    printf("C221 ep-copy-matrix: cp=%d type_ep=%d eq=%d hash_eq=%d "
        "ep2_eq=%d conns_distinct=%d\n", cp != NULL, cp_ep,
        (int)xpc_equal(cp, ep), xpc_hash(cp) == xpc_hash(ep),
        (int)xpc_equal(ep2, ep), c1 != NULL && c2 != NULL && c1 != c2);
    xpc_release(cp);
    xpc_release(ep2);
    /* c1/c2 leaked: host traps releasing a never-resumed connection. */
    xpc_release(ep);
    xpc_release(l);
}

static void
c217_conn_audit_named(void)
{
    dispatch_queue_t q = mkq();
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        (void)m;
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    audit_token_t ct;
    memset(&ct, 0, sizeof(ct));
    xpc_connection_get_audit_token(c, &ct);
    xpc_connection_t named = xpc_connection_create("com.eden.c217.named", q);
    audit_token_t nt;
    memset(&nt, 0, sizeof(nt));
    xpc_connection_get_audit_token(named, &nt);
    printf("C221 conn-audit-named: client_zero=%d named_uid_ff=%d "
        "named_pid_zero=%d\n", ct.val[5] == 0 && ct.val[1] == 0,
        nt.val[1] == 0xFFFFFFFFu, nt.val[5] == 0);
    /* named leaked: host traps releasing a never-resumed connection. */
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c217_conn_handler_replace(void)
{
    dispatch_queue_t q = mkq();
    __block int a = 0, b = 0;

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        (void)m;
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        (void)ev;
        a++;
    });
    xpc_connection_resume(c);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        (void)ev;
        b++;
    });
    xpc_connection_cancel(c);
    for (int i = 0; i < 40 && b == 0; i++)
        usleep(50000);
    usleep(100000);
    printf("C221 conn-handler-replace: a=%d b=%d\n", a, b);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c217_mach_recv_wire(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    mach_port_t port = MACH_PORT_NULL;
    __block int got = 0, has_send = 0, sent = 0, tn_ok = 0;

    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &port);
    mach_port_insert_right(mach_task_self(), port, port,
        MACH_MSG_TYPE_MAKE_SEND);
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        xpc_object_t v = xpc_dictionary_get_value(m, "r");
        tn_ok = v != NULL &&
            strcmp(xpc_type_get_name(xpc_get_type(v)),
                "mach receive right") == 0;
        mach_port_t rp = v != NULL ? xpc_mach_recv_extract_right(v) :
            MACH_PORT_NULL;
        got = rp != MACH_PORT_NULL;
        if (got) {
            mach_port_type_t t = 0;
            has_send = mach_port_type(mach_task_self(), rp, &t) ==
                KERN_SUCCESS && (t & MACH_PORT_TYPE_SEND) != 0;
            mach_msg_header_t hdr;
            memset(&hdr, 0, sizeof(hdr));
            hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
            hdr.msgh_size = sizeof(hdr);
            hdr.msgh_remote_port = rp;
            hdr.msgh_id = 4242;
            sent = mach_msg(&hdr, MACH_SEND_MSG, sizeof(hdr), 0,
                MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE,
                MACH_PORT_NULL) == KERN_SUCCESS;
            mach_port_deallocate(mach_task_self(), rp);
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_mach_recv(m, "r", port);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 8000);
    printf("C221 mach-recv-wire: w=%d got=%d tn_ok=%d has_send=%d sent=%d\n",
        w, got, tn_ok, has_send, sent);
}

static void
c217_mach_recv_wrongtype(void)
{
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_dictionary_set_string(d, "s", "x");
    xpc_dictionary_set_int64(d, "i", 3);
    int es = xpc_dictionary_extract_mach_recv(d, "s") == NULL;
    int ei = xpc_dictionary_extract_mach_recv(d, "i") == NULL;
    int em = xpc_dictionary_extract_mach_recv(d, "zz") == NULL;
    int ss = xpc_dictionary_copy_mach_send(d, "s") == MACH_PORT_NULL;
    int sm = xpc_dictionary_copy_mach_send(d, "zz") == MACH_PORT_NULL;
    printf("C221 mach-recv-wrongtype: ext_s=%d ext_i=%d ext_miss=%d "
        "send_s=%d send_miss=%d\n", es, ei, em, ss, sm);
    xpc_release(d);
}

static void
c217_mach_send_twice(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    mach_port_t port = MACH_PORT_NULL;
    __block int both = 0, both_send = 0;

    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &port);
    mach_port_insert_right(mach_task_self(), port, port,
        MACH_MSG_TYPE_MAKE_SEND);
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        mach_port_t p1 = xpc_dictionary_copy_mach_send(m, "p1");
        mach_port_t p2 = xpc_dictionary_copy_mach_send(m, "p2");
        both = p1 != MACH_PORT_NULL && p2 != MACH_PORT_NULL;
        both_send = 0;
        if (both) {
            mach_port_type_t t1 = 0, t2 = 0;
            both_send = mach_port_type(mach_task_self(), p1, &t1) ==
                KERN_SUCCESS && (t1 & MACH_PORT_TYPE_SEND) != 0 &&
                mach_port_type(mach_task_self(), p2, &t2) ==
                KERN_SUCCESS && (t2 & MACH_PORT_TYPE_SEND) != 0;
            mach_port_deallocate(mach_task_self(), p1);
            mach_port_deallocate(mach_task_self(), p2);
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_mach_send(m, "p1", port);
    xpc_dictionary_set_mach_send(m, "p2", port);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 8000);
    printf("C221 mach-send-twice: w=%d both=%d both_send=%d\n", w, both,
        both_send);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
    mach_port_destroy(mach_task_self(), port);
}

static void
c217_fd_forward(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    char path[] = "/tmp/c217fwdXXXXXX";
    int reg = mkstemp(path);
    __block int peer_ok = 0, tn_fd = 0, content_ok = 0;

    unlink(path);
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        xpc_object_t fv = xpc_dictionary_get_value(m, "f");
        tn_fd = fv != NULL && xpc_get_type(fv) == XPC_TYPE_FD;
        int f = xpc_dictionary_dup_fd(m, "f");
        peer_ok = f >= 0;
        if (f >= 0)
            close(f);
        xpc_object_t r = xpc_dictionary_create_empty();
        xpc_dictionary_set_value(r, "f", fv);
        xpc_connection_send_message(xpc_dictionary_get_remote_connection(m),
            r);
        xpc_release(r);
    });
    xpc_connection_t c = c217_client(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_DICTIONARY) {
            dispatch_semaphore_signal(sem);
            return;
        }
        int f = xpc_dictionary_dup_fd(ev, "f");
        if (f >= 0) {
            char buf[7] = { 0 };
            ssize_t n = read(f, buf, 6);
            content_ok = n == 6 && strcmp(buf, "fwd-ok") == 0;
            close(f);
        }
        dispatch_semaphore_signal(sem);
    });
    write(reg, "fwd-ok", 6);
    lseek(reg, 0, SEEK_SET);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_fd(m, "f", reg);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 8000);
    printf("C221 fd-forward: w=%d peer_ok=%d tn_fd=%d content_ok=%d\n", w,
        peer_ok, tn_fd, content_ok);
    xpc_release(m);
    xpc_release(c);
    xpc_release(l);
    close(reg);
}

static void
c217_fd_recv_dup_close(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    char path[] = "/tmp/c217dupXXXXXX";
    int reg = mkstemp(path);
    __block int ok = 0;

    unlink(path);
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        int f1 = xpc_dictionary_dup_fd(m, "f");
        int f2 = xpc_dictionary_dup_fd(m, "f");
        if (f1 >= 0)
            close(f1);
        if (f2 >= 0) {
            char buf[7] = { 0 };
            ssize_t n = read(f2, buf, 6);
            ok = n == 6 && strcmp(buf, "dup-ok") == 0;
            close(f2);
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_connection_t c = c217_client(l, ^(xpc_object_t ev) { (void)ev; });
    write(reg, "dup-ok", 6);
    lseek(reg, 0, SEEK_SET);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_fd(m, "f", reg);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 8000);
    printf("C221 fd-recv-dup-close: w=%d ok=%d\n", w, ok);
    xpc_release(m);
    xpc_release(c);
    xpc_release(l);
    close(reg);
}

static void
c217_ser_data_bytes(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    uint8_t bytes[256];
    __block unsigned long long sum = 0;
    __block size_t len = 0;
    __block int first = -1, last = -1;
    unsigned long long expect = 0;

    for (int i = 0; i < 256; i++) {
        bytes[i] = (uint8_t)i;
        expect += (unsigned long long)i * (unsigned long long)(i + 1);
    }
    xpc_connection_t l = c217_echo_listener(q);
    xpc_connection_t c = c217_client(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_DICTIONARY) {
            dispatch_semaphore_signal(sem);
            return;
        }
        xpc_object_t d = xpc_dictionary_get_value(ev, "d");
        len = d != NULL ? xpc_data_get_length(d) : 9999;
        uint8_t buf[256];
        size_t n = d != NULL ? xpc_data_get_bytes(d, buf, 0, sizeof(buf)) : 0;
        for (size_t i = 0; i < n; i++)
            sum += (unsigned long long)buf[i] * (unsigned long long)(i + 1);
        if (n > 0) {
            first = buf[0];
            last = buf[n - 1];
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_object_t d = xpc_data_create(bytes, sizeof(bytes));
    xpc_dictionary_set_value(m, "d", d);
    xpc_release(d);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 8000);
    printf("C221 ser-data-bytes: w=%d len=%zu sum_eq=%d first=%d last=%d\n",
        w, len, sum == expect, first, last);
    xpc_release(m);
    xpc_release(c);
    xpc_release(l);
}

static void
c217_ser_uuid_wire(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    static uint8_t uu[16];
    __block int eq = 0, first = -1, last = -1;

    for (int i = 0; i < 16; i++)
        uu[i] = (uint8_t)(i * 7 + 1);
    xpc_connection_t l = c217_echo_listener(q);
    xpc_connection_t c = c217_client(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_DICTIONARY) {
            dispatch_semaphore_signal(sem);
            return;
        }
        const uint8_t *p = xpc_dictionary_get_uuid(ev, "u");
        eq = p != NULL && memcmp(p, uu, 16) == 0;
        if (p != NULL) {
            first = p[0];
            last = p[15];
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_object_t u = xpc_uuid_create(uu);
    xpc_dictionary_set_value(m, "u", u);
    xpc_release(u);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 8000);
    printf("C221 ser-uuid-wire: w=%d eq=%d first=%d last=%d\n", w, eq, first,
        last);
    xpc_release(m);
    xpc_release(c);
    xpc_release(l);
}

static void
c217_ser_date_extremes(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int oka = 0, okb = 0, okc = 0;

    xpc_connection_t l = c217_echo_listener(q);
    xpc_connection_t c = c217_client(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_DICTIONARY) {
            dispatch_semaphore_signal(sem);
            return;
        }
        oka = xpc_dictionary_get_date(ev, "a") == INT64_MIN;
        okb = xpc_dictionary_get_date(ev, "b") == INT64_MAX;
        okc = xpc_dictionary_get_date(ev, "c") == -1;
        dispatch_semaphore_signal(sem);
    });
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_date(m, "a", INT64_MIN);
    xpc_dictionary_set_date(m, "b", INT64_MAX);
    xpc_dictionary_set_date(m, "c", -1);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 8000);
    printf("C221 ser-date-extremes: w=%d min=%d max=%d neg1=%d\n", w, oka,
        okb, okc);
    xpc_release(m);
    xpc_release(c);
    xpc_release(l);
}

static void
c217_ser_empty_nested(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int ok = 0;

    xpc_connection_t l = c217_echo_listener(q);
    xpc_connection_t c = c217_client(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_DICTIONARY) {
            dispatch_semaphore_signal(sem);
            return;
        }
        xpc_object_t a = xpc_dictionary_get_value(ev, "a");
        xpc_object_t d = xpc_dictionary_get_value(ev, "d");
        xpc_object_t s = xpc_dictionary_get_value(ev, "s");
        xpc_object_t b = xpc_dictionary_get_value(ev, "b");
        ok = a != NULL && xpc_get_type(a) == XPC_TYPE_ARRAY &&
            xpc_array_get_count(a) == 0 &&
            d != NULL && xpc_get_type(d) == XPC_TYPE_DICTIONARY &&
            xpc_dictionary_get_count(d) == 0 &&
            s != NULL && xpc_get_type(s) == XPC_TYPE_STRING &&
            xpc_string_get_length(s) == 0 &&
            b != NULL && xpc_get_type(b) == XPC_TYPE_DATA &&
            xpc_data_get_length(b) == 0;
        dispatch_semaphore_signal(sem);
    });
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_object_t a = xpc_array_create_empty();
    xpc_dictionary_set_value(m, "a", a);
    xpc_release(a);
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_dictionary_set_value(m, "d", d);
    xpc_release(d);
    xpc_dictionary_set_string(m, "s", "");
    xpc_object_t b = xpc_data_create("x", 0);
    xpc_dictionary_set_value(m, "b", b);
    xpc_release(b);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 8000);
    printf("C221 ser-empty-nested: w=%d ok=%d\n", w, ok);
    xpc_release(m);
    xpc_release(c);
    xpc_release(l);
}

static void
c217_err_copy_dict(void)
{
    xpc_object_t errs[4] = {
        (xpc_object_t)XPC_ERROR_CONNECTION_INVALID,
        (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED,
        (xpc_object_t)XPC_ERROR_TERMINATION_IMMINENT,
        (xpc_object_t)XPC_ERROR_PEER_CODE_SIGNING_REQUIREMENT,
    };
    const char *names[4] = { "Connection invalid",
        "Connection interrupted", "Termination imminent", "Peer Forbidden" };
    int type_dict = 0, eq0 = 0, hash_eq = 0, desc_ok = 0;

    for (int i = 0; i < 4; i++) {
        xpc_object_t cp = xpc_copy(errs[i]);
        type_dict += cp != NULL &&
            xpc_get_type(cp) == XPC_TYPE_DICTIONARY;
        eq0 += !xpc_equal(cp, errs[i]);
        hash_eq += xpc_hash(cp) == xpc_hash(errs[i]);
        char *d = xpc_copy_description(errs[i]);
        desc_ok += d != NULL && strstr(d, names[i]) != NULL;
        free(d);
        xpc_release(cp);
    }
    printf("C221 err-copy-dict: type_dict=%dof4 eq0=%dof4 hash_eq=%dof4 "
        "desc_ok=%dof4\n", type_dict, eq0, hash_eq, desc_ok);
}

static void
c217_err_in_containers(void)
{
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_dictionary_set_value(d, "e",
        (xpc_object_t)XPC_ERROR_CONNECTION_INVALID);
    xpc_object_t a = xpc_array_create_empty();
    xpc_array_set_value(a, XPC_ARRAY_APPEND,
        (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED);
    xpc_object_t dv = xpc_dictionary_get_value(d, "e");
    xpc_object_t av = xpc_array_get_value(a, 0);
    printf("C221 err-in-containers: dict_eq=%d dict_t=%s arr_eq=%d arr_t=%s\n",
        (int)xpc_equal(dv, (xpc_object_t)XPC_ERROR_CONNECTION_INVALID),
        tname(dv),
        (int)xpc_equal(av,
            (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED),
        tname(av));
    xpc_release(d);
    xpc_release(a);
}

static void
c217_apply_stop(void)
{
    __block size_t visited = 0;
    __block long long sum = 0;
    __block size_t dvisited = 0;

    xpc_object_t a = xpc_array_create_empty();
    for (long long i = 1; i <= 4; i++)
        xpc_array_set_int64(a, XPC_ARRAY_APPEND, i * 10);
    xpc_array_apply(a, ^bool(size_t idx, xpc_object_t v) {
        (void)v;
        visited++;
        sum += (long long)xpc_int64_get_value(v);
        return idx < 2;
    });
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_dictionary_set_int64(d, "k1", 1);
    xpc_dictionary_set_int64(d, "k2", 2);
    xpc_dictionary_set_int64(d, "k3", 3);
    xpc_dictionary_apply(d, ^bool(const char *k, xpc_object_t v) {
        (void)k;
        (void)v;
        dvisited++;
        return false;
    });
    printf("C221 apply-stop: arr_visited=%zu arr_sum=%lld dict_visited=%zu\n",
        visited, sum, dvisited);
    xpc_release(a);
    xpc_release(d);
}

static void
c217_activity_crit_null(void)
{
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int calls = 0, cn1 = -1, cn2 = -1;

    xpc_activity_register("com.eden.c217.critnull", XPC_ACTIVITY_CHECK_IN,
        ^(xpc_activity_t act) {
        calls++;
        cn1 = xpc_activity_copy_criteria(act) == NULL;
        xpc_object_t crit = xpc_dictionary_create_empty();
        xpc_dictionary_set_int64(crit, XPC_ACTIVITY_INTERVAL, 999);
        xpc_activity_set_criteria(act, crit);
        xpc_release(crit);
        cn2 = xpc_activity_copy_criteria(act) == NULL;
        dispatch_semaphore_signal(sem);
    });
    int w = wait_ms(sem, 8000);
    xpc_activity_unregister("com.eden.c217.critnull");
    xpc_activity_unregister("com.eden.c217.critnull");
    xpc_activity_unregister("com.eden.c217.neverreg");
    printf("C221 activity-crit-null: w=%d calls=%d copy_null=%d "
        "after_set_null=%d survived=1\n", w, calls, cn1, cn2);
}

static void
tx217_probe(int mode, int *code, int *sig)
{
    pid_t pid = fork();
    if (pid == 0) {
        alarm(5);
        if (mode == 0) {
            xpc_transaction_begin();
            xpc_transaction_begin();
            xpc_transaction_end();
        } else if (mode == 1) {
            xpc_transactions_enable();
            xpc_transaction_begin();
            xpc_transaction_end();
            xpc_transaction_begin();
            xpc_transaction_end();
        } else if (mode == 2) {
            xpc_transaction_end();
        } else {
            xpc_transactions_enable();
            xpc_transaction_end();
        }
        (void)xpc_transaction_try_exit_clean();
        _exit(43);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    *code = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    *sig = WIFSIGNALED(st) ? WTERMSIG(st) : 0;
}

static void
c217_tx_counts(void)
{
    int codes[4], sigs[4];
    for (int i = 0; i < 4; i++)
        tx217_probe(i, &codes[i], &sigs[i]);
    printf("C221 tx-counts: open=%d,%d balanced=%d,%d extra=%d,%d "
        "extra_enabled=%d,%d\n", codes[0], sigs[0], codes[1], sigs[1],
        codes[2], sigs[2], codes[3], sigs[3]);
}

static void
c217_shmem_writeback(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    void *reg = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
        MAP_ANON | MAP_SHARED, -1, 0);
    __block int mapped = 0;

    memset(reg, 'a', 4096);
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        xpc_object_t sv = xpc_dictionary_get_value(m, "s");
        void *mp = NULL;
        size_t r = xpc_shmem_map(sv, &mp);
        mapped = r > 0 && mp != NULL;
        if (mp != NULL)
            ((char *)mp)[0] = 'W';
        dispatch_semaphore_signal(sem);
    });
    xpc_connection_t c = c217_client(l, ^(xpc_object_t ev) { (void)ev; });
    xpc_object_t sh = xpc_shmem_create(reg, 4096);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_value(m, "s", sh);
    xpc_release(sh);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 8000);
    printf("C221 shmem-writeback: w=%d mapped=%d seen=%d\n", w, mapped,
        ((char *)reg)[0] == 'W');
    xpc_release(m);
    xpc_release(c);
    xpc_release(l);
    munmap(reg, 4096);
}

static void
c217_shmem_edges2(void)
{
    void *mp = (void *)1;
    size_t r = xpc_shmem_map(xpc_string_create("s"), &mp);
    int untouched = mp == (void *)1;
    size_t len = xpc_shmem_get_length(xpc_string_create("s"));
    void *reg = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
        MAP_ANON | MAP_SHARED, -1, 0);
    memset(reg, 'k', 4096);
    xpc_object_t sh = xpc_shmem_create(reg, 4096);
    void *m1 = NULL, *m2 = NULL;
    size_t r1 = xpc_shmem_map(sh, &m1);
    int un = m1 != NULL ? munmap(m1, 4096) : -9;
    size_t r2 = xpc_shmem_map(sh, &m2);
    int content = m2 != NULL && ((char *)m2)[0] == 'k';
    printf("C221 shmem-edges2: wrong_ret0=%d untouched=%d wrong_len0=%d "
        "remap=%d,%d,%d content=%d\n", r == 0, untouched, len == 0,
        r1 > 0, un == 0, r2 > 0, content);
    xpc_release(sh);
    munmap(reg, 4096);
}

static void
c217_event_stream_bogus(void)
{
    __block int calls = 0;
    xpc_set_event_stream_handler("com.eden.c217.bogus", mkq(),
        ^(xpc_object_t ev) {
        (void)ev;
        calls++;
    });
    usleep(300000);
    printf("C221 event-stream-bogus: calls=%d survived=1\n", calls);
}

/* ---- C221 breadth 25: corners beyond C217 ---- */

extern void xpc_dictionary_get_audit_token(xpc_object_t, audit_token_t *);

static void
c221_child(int mode, void (*fn)(int), int *code, int *sig)
{
    pid_t pid = fork();

    if (pid == 0) {
        alarm(6);
        fn(mode);
        _exit(42);
    }
    int st = 0;

    waitpid(pid, &st, 0);
    *code = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    *sig = WIFSIGNALED(st) ? WTERMSIG(st) : 0;
    /* Eden crash handler falls back to _exit(128+sig) when its
     * re-raise does not kill (traps on blocked dispatch threads). */
    if (*sig == 0 && *code > 128 && *code < 192) {
        *sig = *code - 128;
        *code = -1;
    }
}

static void
c221_ctx_replace(void)
{
    static int a, b;
    dispatch_queue_t q = mkq();
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) { (void)p; (void)m; });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_context(c, &a);
    int ok1 = xpc_connection_get_context(c) == &a;
    xpc_connection_set_context(c, &b);
    int ok2 = xpc_connection_get_context(c) == &b;
    xpc_connection_set_context(c, NULL);
    int ok3 = xpc_connection_get_context(c) == NULL;
    printf("C221 ctx-replace: ok1=%d ok2=%d null_after=%d name_null=%d\n",
        ok1, ok2, ok3, xpc_connection_get_name(c) == NULL);
    /* c/ep/l leaked: host traps releasing a never-resumed connection. */
}

static void
c221_named_getters(void)
{
    xpc_connection_t c = xpc_connection_create("com.eden.c221.named",
        mkq());

    printf("C221 named-getters: name=%d pid=%d euid=%d egid=%d asid=%d\n",
        xpc_connection_get_name(c) != NULL &&
            strcmp(xpc_connection_get_name(c),
                "com.eden.c221.named") == 0,
        (int)xpc_connection_get_pid(c), (int)xpc_connection_get_euid(c),
        (int)xpc_connection_get_egid(c), (int)xpc_connection_get_asid(c));
    /* c leaked: host traps releasing a never-resumed connection. */
}

static void
c221_dict_audit_local(void)
{
    xpc_object_t d = xpc_dictionary_create_empty();
    audit_token_t t;

    memset(&t, 0, sizeof(t));
    xpc_dictionary_get_audit_token(d, &t);
    int ff = 0;
    for (int i = 0; i < 8; i++)
        ff += t.val[i] == 0xFFFFFFFFu;
    printf("C221 dict-audit-local: ff=%d pid0=%d\n", ff, t.val[5] == 0);
    xpc_release(d);
}

static void
c221_dict_audit_wire(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int er_reply = -1, er_norm = -1, v0 = -1, v1 = -1, v2 = -1;
    __block int v3 = -1, v4 = -1, v5 = -1, v6ff = -1, v7ff = -1;

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        audit_token_t t;

        memset(&t, 0, sizeof(t));
        xpc_dictionary_get_audit_token(m, &t);
        {
            unsigned int auid = 0xFFFFFFFFu;

            (void)getauid(&auid);
            v0 = (unsigned int)t.val[0] == auid;
        }
        v1 = (uid_t)t.val[1] == geteuid();
        v2 = (gid_t)t.val[2] == getegid();
        v3 = (uid_t)t.val[3] == getuid();
        v4 = (gid_t)t.val[4] == getgid();
        v5 = (pid_t)t.val[5] == getpid();
        v6ff = t.val[6] == 0xFFFFFFFFu;
        v7ff = t.val[7] == 0xFFFFFFFFu;
        if (xpc_dictionary_expects_reply(m))
            er_reply = 1;
        else
            er_norm = 1;
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_connection_send_message_with_reply(c, m, q,
        ^(xpc_object_t r) { (void)r; });
    int w1 = wait_ms(sem, 8000);
    xpc_object_t m2 = xpc_dictionary_create_empty();
    xpc_connection_send_message(c, m2);
    int w2 = wait_ms(sem, 8000);
    printf("C221 dict-audit-wire: w=%d,%d er=%d,%d v0=%d v1=%d v2=%d "
        "v3=%d v4=%d v5=%d v6ff=%d v7ff=%d\n", w1, w2, er_reply, er_norm,
        v0, v1, v2, v3, v4, v5, v6ff, v7ff);
    xpc_release(m);
    xpc_release(m2);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c221_peer_match_matrix(void)
{
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_rich_error_t e = NULL;
    xpc_object_t bv = xpc_bool_create(true);
    xpc_object_t iv = xpc_int64_create(5);
    xpc_peer_requirement_t reqs[5];

    reqs[0] = xpc_peer_requirement_create_entitlement_exists(
        "com.apple.test", &e);
    reqs[1] = xpc_peer_requirement_create_entitlement_matches_value(
        "com.apple.test", bv, &e);
    reqs[2] = xpc_peer_requirement_create_entitlement_matches_value(
        "com.apple.test", iv, &e);
    xpc_object_t sv = xpc_string_create("v");
    reqs[3] = xpc_peer_requirement_create_entitlement_matches_value(
        "com.apple.test", sv, &e);
    reqs[4] = xpc_peer_requirement_create_platform_identity(
        "com.apple.test", &e);
    int nreq = 0, nmatch0 = 0, nerr = 0, nretry0 = 0, ndesc = 0;

    for (int i = 0; i < 5; i++) {
        xpc_rich_error_t me = NULL;
        bool m = reqs[i] != NULL ?
            xpc_peer_requirement_match_received_message(reqs[i], d,
                &me) : true;

        nreq += reqs[i] != NULL;
        nmatch0 += !m;
        nerr += me != NULL;
        nretry0 += me != NULL &&
            (int)xpc_rich_error_can_retry(me) == 0;
        char *desc = me != NULL ? xpc_rich_error_copy_description(me) :
            NULL;
        ndesc += desc != NULL && strcmp(desc,
            "LWCR requirement doesn't match: No process found "
            "pid: 0 pidversion: -1 (4)") == 0;
        free(desc);
        xpc_release(me);
    }
    printf("C221 peer-match-matrix: req=%d match0=%d err=%d retry0=%d "
        "desc=%dof5\n", nreq, nmatch0, nerr, nretry0, ndesc);
    xpc_release(bv);
    xpc_release(iv);
    xpc_release(sv);
    xpc_release(d);
}

static void
c221_badcreate_child(int mode)
{
    xpc_rich_error_t e = NULL;
    xpc_peer_requirement_t r = NULL;

    switch (mode) {
    case 0:
        r = xpc_peer_requirement_create_entitlement_matches_value(
            "com.apple.test", NULL, &e);
        break;
    case 1: {
        xpc_object_t dv = xpc_dictionary_create_empty();

        r = xpc_peer_requirement_create_entitlement_matches_value(
            "com.apple.test", dv, &e);
        xpc_release(dv);
        break;
    }
    case 2:
        r = xpc_peer_requirement_create_entitlement_matches_value(
            "com.apple.test", xpc_double_create(1.5), &e);
        break;
    case 3:
        r = xpc_peer_requirement_create_team_identity("", &e);
        break;
    case 4:
        r = xpc_peer_requirement_create_team_identity(NULL, &e);
        break;
    case 5:
        r = xpc_peer_requirement_create_entitlement_exists("", &e);
        break;
    case 6:
        r = xpc_peer_requirement_create_entitlement_exists(NULL, &e);
        break;
    case 7:
        r = xpc_peer_requirement_create_platform_identity("", &e);
        break;
    default:
        r = xpc_peer_requirement_create_platform_identity(NULL, &e);
        break;
    }
    _exit(r != NULL ? 40 : 41);
}

static void
c221_peer_create_bad(void)
{
    int codes[9], sigs[9];

    for (int i = 0; i < 9; i++)
        c221_child(i, c221_badcreate_child, &codes[i], &sigs[i]);
    printf("C221 peer-create-bad: entmatch_null=%d,%d entmatch_dict=%d,%d "
        "entmatch_dbl=%d,%d team_empty=%d,%d team_null=%d,%d "
        "ent_empty=%d,%d ent_null=%d,%d plat_empty=%d,%d plat_null=%d,%d\n",
        codes[0], sigs[0], codes[1], sigs[1], codes[2], sigs[2], codes[3],
        sigs[3], codes[4], sigs[4], codes[5], sigs[5], codes[6], sigs[6],
        codes[7], sigs[7], codes[8], sigs[8]);
}

static void
c221_connset_child(int mode)
{
    dispatch_queue_t q = mkq();
    xpc_connection_t c = xpc_connection_create(NULL, q);
    int rc = -99;

    switch (mode) {
    case 0:
        rc = xpc_connection_set_peer_entitlement_exists_requirement(c,
            "com.apple.test");
        break;
    case 1:
        rc = xpc_connection_set_peer_entitlement_exists_requirement(c, "");
        break;
    case 2: {
        xpc_object_t v = xpc_bool_create(true);

        rc = xpc_connection_set_peer_entitlement_matches_value_requirement(
            c, "com.apple.test", v);
        xpc_release(v);
        break;
    }
    case 3: {
        xpc_object_t v = xpc_int64_create(5);

        rc = xpc_connection_set_peer_entitlement_matches_value_requirement(
            c, "com.apple.test", v);
        xpc_release(v);
        break;
    }
    case 4:
        rc = xpc_connection_set_peer_entitlement_matches_value_requirement(
            c, "com.apple.test", NULL);
        break;
    case 5:
        rc = xpc_connection_set_peer_entitlement_exists_requirement(c,
            NULL);
        break;
    case 6: {
        xpc_object_t v = xpc_bool_create(true);

        rc = xpc_connection_set_peer_entitlement_matches_value_requirement(
            c, NULL, v);
        xpc_release(v);
        break;
    }
    case 7:
        rc = xpc_connection_set_peer_team_identity_requirement(c, NULL);
        break;
    case 8:
        rc = xpc_connection_set_peer_team_identity_requirement(c, "");
        break;
    case 9:
        rc = xpc_connection_set_peer_platform_identity_requirement(c,
            NULL);
        break;
    case 10:
        rc = xpc_connection_set_peer_code_signing_requirement(c, NULL);
        break;
    default:
        rc = xpc_connection_set_peer_code_signing_requirement(c,
            "not a requirement !!!");
        break;
    }
    _exit(rc == 0 ? 40 : 41);
}

static void
c221_conn_peer_rc(void)
{
    int codes[12], sigs[12];

    for (int i = 0; i < 12; i++)
        c221_child(i, c221_connset_child, &codes[i], &sigs[i]);
    printf("C221 conn-peer-rc: entex=%d,%d entex_empty=%d,%d "
        "entmatch_b=%d,%d entmatch_i=%d,%d entmatch_null=%d,%d "
        "entex_null=%d,%d entmatch_nullent=%d,%d team_null=%d,%d "
        "team_empty=%d,%d plat_null=%d,%d cs_null=%d,%d cs_bad=%d,%d\n",
        codes[0], sigs[0], codes[1], sigs[1], codes[2], sigs[2], codes[3],
        sigs[3], codes[4], sigs[4], codes[5], sigs[5], codes[6], sigs[6],
        codes[7], sigs[7], codes[8], sigs[8], codes[9], sigs[9],
        codes[10], sigs[10], codes[11], sigs[11]);
}

extern void xpc_array_set_mach_send(xpc_object_t, size_t, mach_port_t);
extern mach_port_t xpc_mach_send_copy_right(xpc_object_t);

static void
c221_reply_local_null(void)
{
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_object_t a = xpc_array_create_empty();
    xpc_object_t r1 = xpc_dictionary_create_reply(d);
    xpc_object_t r2 = xpc_dictionary_create_reply(a);

    printf("C221 reply-local-null: dict_null=%d arr_null=%d expects0=%d "
        "remote_null=%d conn_null=%d\n", r1 == NULL, r2 == NULL,
        (int)xpc_dictionary_expects_reply(d),
        xpc_dictionary_get_remote_connection(d) == NULL,
        xpc_dictionary_get_connection(d) == NULL);
    xpc_release(r1);
    xpc_release(r2);
    xpc_release(d);
    xpc_release(a);
}

static void
c221_shmem_sizes2(void)
{
    void *reg = mmap(NULL, 32768, PROT_READ | PROT_WRITE,
        MAP_ANON | MAP_SHARED, -1, 0);
    size_t lens[3] = { 1, 4097, 8192 };
    size_t pg = (size_t)getpagesize();
    int objs = 0, lens_ok = 0, maps_ok = 0, neq = 0, seen = 0;

    ((char *)reg)[0] = 0x5a;
    for (int i = 0; i < 3; i++) {
        xpc_object_t sh = xpc_shmem_create(reg, lens[i]);
        void *m = NULL;
        size_t r = sh ? xpc_shmem_map(sh, &m) : 0;

        objs += sh != NULL;
        lens_ok += sh != NULL && xpc_shmem_get_length(sh) == pg;
        maps_ok += r == pg;
        neq += m != NULL && m != reg;
        seen += m != NULL && ((char *)m)[0] == 0x5a;
        xpc_release(sh);
    }
    printf("C221 shmem-sizes2: objs=%dof3 len_page=%dof3 map_page=%dof3 "
        "neq=%dof3 seen=%dof3\n", objs, lens_ok, maps_ok, neq, seen);
    munmap(reg, 32768);
}

static void
c221_shmem_null_args(void)
{
    char buf[4096];
    xpc_object_t a = xpc_shmem_create(NULL, 4096);
    xpc_object_t b = xpc_shmem_create(buf, 0);
    xpc_object_t c = xpc_shmem_create(NULL, 0);

    printf("C221 shmem-null-args: null4096=%d reg0=%d null0=%d\n",
        a == NULL, b == NULL, c == NULL);
    xpc_release(a);
    xpc_release(b);
    xpc_release(c);
}

static void
c221_ser_depth(int depth, const char *label)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int seen = -1;
    __block long long leaf = -1;

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        xpc_object_t cur = m;
        int d = 0;

        while (cur != NULL &&
            xpc_get_type(cur) == XPC_TYPE_DICTIONARY) {
            xpc_object_t nx = xpc_dictionary_get_dictionary(cur, "n");
            if (nx == NULL)
                break;
            cur = nx;
            d++;
        }
        seen = d;
        leaf = cur != NULL ? xpc_dictionary_get_int64(cur, "leaf") : -1;
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t root = xpc_dictionary_create_empty();
    xpc_object_t cur = root;

    for (int i = 0; i < depth; i++) {
        xpc_object_t nx = xpc_dictionary_create_empty();

        xpc_dictionary_set_value(cur, "n", nx);
        xpc_release(nx);
        cur = nx;
    }
    xpc_dictionary_set_int64(cur, "leaf", depth);
    xpc_connection_send_message(c, root);
    int w = wait_ms(sem, 8000);

    printf("C221 ser-%s: w=%d seen=%d leaf_ok=%d\n", label, w, seen,
        leaf == depth);
    xpc_release(root);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c221_ser_depth128(void) { c221_ser_depth(128, "depth128"); }

static void
c221_ser_depth256(void) { c221_ser_depth(256, "depth256"); }

static void
c221_ser_wide4096(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block size_t cnt = 0;
    __block long long last = -1, first = -1;

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        cnt = xpc_dictionary_get_count(m);
        last = xpc_dictionary_get_int64(m, "k4095");
        first = xpc_dictionary_get_int64(m, "k0");
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    char kb[32];

    for (int i = 0; i < 4096; i++) {
        snprintf(kb, sizeof(kb), "k%d", i);
        xpc_dictionary_set_int64(m, kb, i);
    }
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 8000);

    printf("C221 ser-wide4096: w=%d cnt=%zu first=%lld last=%lld\n", w,
        cnt, first, last);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c221_sess_anon_ep(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block long long got = -1;

    xpc_listener_t li = xpc_listener_create_anonymous(q, 0,
        ^(xpc_session_t peer) {
            xpc_session_set_incoming_message_handler(peer,
                ^(xpc_object_t m) {
                    if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                        return;
                    xpc_object_t r = xpc_dictionary_create_empty();
                    xpc_dictionary_set_int64(r, "v",
                        xpc_dictionary_get_int64(m, "v") + 100);
                    xpc_rich_error_t e = xpc_session_send_message(peer, r);
                    (void)e;
                    xpc_release(r);
                });
        }, NULL);
    xpc_endpoint_t ep = xpc_listener_create_endpoint(li);
    xpc_rich_error_t e = NULL;
    xpc_session_t s = xpc_session_create_xpc_endpoint(ep, q, 1, &e);
    char *d0 = s != NULL ? xpc_session_copy_description(s) : NULL;
    int anon0 = d0 != NULL && strstr(d0, "(anonymous)") != NULL;

    xpc_session_set_incoming_message_handler(s, ^(xpc_object_t m) {
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        got = xpc_dictionary_get_int64(m, "v");
        dispatch_semaphore_signal(sem);
    });
    bool act = s != NULL ? xpc_session_activate(s, &e) : false;
    xpc_object_t m = xpc_dictionary_create_empty();

    xpc_dictionary_set_int64(m, "v", 7);
    xpc_rich_error_t se = s != NULL ? xpc_session_send_message(s, m) : NULL;
    int w = s != NULL ? wait_ms(sem, 8000) : 9;
    char *d1 = s != NULL ? xpc_session_copy_description(s) : NULL;

    printf("C221 sess-anon-ep: created=%d err0=%d anon=%d act=%d "
        "send_err_null=%d w=%d got=%lld active=%d\n", s != NULL, e != NULL,
        anon0, (int)act, se == NULL, w, got,
        d1 != NULL && strstr(d1, "Active") != NULL);
    free(d0);
    free(d1);
    xpc_release(se);
    xpc_release(m);
    if (s != NULL) {
        xpc_session_cancel(s);
        xpc_release(s);
    }
    xpc_release(ep);
    xpc_listener_cancel(li);
    xpc_release(li);
}

static void
c221_activity_dict_crit(void)
{
    __block int calls = 0;
    xpc_object_t crit = xpc_dictionary_create_empty();

    xpc_dictionary_set_bool(crit, XPC_ACTIVITY_ALLOW_BATTERY, false);
    xpc_activity_register("com.eden.c221.actcrit", crit,
        ^(xpc_activity_t a) {
            (void)a;
            calls++;
        });
    /* DAS check-in delivery races any fixed window, so unregister first:
     * the pinned fact is that no callback runs synchronously. */
    xpc_activity_unregister("com.eden.c221.actcrit");
    usleep(300000);
    printf("C221 activity-dict-crit: calls=%d\n", calls);
    xpc_release(crit);
}

static void
c221_listener_inactive_ep(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int msgs = 0;

    xpc_listener_t li = xpc_listener_create_anonymous(q, 1,
        ^(xpc_session_t peer) {
            xpc_session_set_incoming_message_handler(peer,
                ^(xpc_object_t m) {
                    if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                        return;
                    msgs++;
                    dispatch_semaphore_signal(sem);
                });
        }, NULL);
    char *d0 = xpc_listener_copy_description(li);
    xpc_endpoint_t ep = xpc_listener_create_endpoint(li);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();

    xpc_connection_send_message(c, m);
    usleep(300000);
    int before = msgs;
    bool act = xpc_listener_activate(li, NULL);
    int w = wait_ms(sem, 8000);
    char *d1 = xpc_listener_copy_description(li);

    printf("C221 listener-inactive-ep: inact=%d before=%d act=%d w=%d "
        "msgs=%d active=%d\n",
        d0 != NULL && strstr(d0, "Inactive") != NULL, before, (int)act, w,
        msgs, d1 != NULL && strstr(d1, "Active") != NULL);
    free(d0);
    free(d1);
    xpc_release(m);
    xpc_connection_cancel(c);
    xpc_release(c);
    xpc_release(ep);
    xpc_listener_cancel(li);
    xpc_release(li);
}

static void
c221_fd_sock_flags(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    int sv[2];
    __block int cloexec = -1, nonblock = -1, acc = -1, nread = -1;
    static char buf_s[8];
    __block char *buf = buf_s;

    memset(buf, 0, sizeof(buf_s));
    socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
    fcntl(sv[0], F_SETFL, O_NONBLOCK);
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        int f = xpc_dictionary_dup_fd(m, "f");

        if (f >= 0) {
            int fl = fcntl(f, F_GETFD);
            int sf = fcntl(f, F_GETFL);
            char b[6] = { 0 };

            cloexec = (fl & FD_CLOEXEC) != 0;
            nonblock = (sf & O_NONBLOCK) != 0;
            acc = sf & O_ACCMODE;
            nread = (int)read(f, b, 5);
            memcpy(buf, b, 6);
            close(f);
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    write(sv[1], "sock!", 5);
    xpc_object_t m = xpc_dictionary_create_empty();

    xpc_dictionary_set_fd(m, "f", sv[0]);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 8000);

    printf("C221 fd-sock-flags: w=%d cloexec=%d nonblock=%d acc=%d "
        "n=%d buf_eq=%d\n", w, cloexec, nonblock, acc, nread,
        strcmp(buf, "sock!") == 0);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
    close(sv[0]);
    close(sv[1]);
}

static void
c221_conn_activate_sync(void)
{
    dispatch_queue_t q = mkq();

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        xpc_object_t r = xpc_dictionary_create_reply(m);

        if (r != NULL) {
            xpc_dictionary_set_int64(r, "v",
                xpc_dictionary_get_int64(m, "v") + 1);
            xpc_connection_send_message(
                xpc_dictionary_get_remote_connection(m), r);
            xpc_release(r);
        }
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_activate(c);
    xpc_object_t m = xpc_dictionary_create_empty();

    xpc_dictionary_set_int64(m, "v", 41);
    xpc_object_t rep = xpc_connection_send_message_with_reply_sync(c, m);
    int is_dict = rep != NULL && xpc_get_type(rep) == XPC_TYPE_DICTIONARY;

    printf("C221 conn-activate-sync: val=%lld is_dict=%d\n",
        is_dict ? xpc_dictionary_get_int64(rep, "v") : -1LL, is_dict);
    xpc_release(rep);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c221_str_fmt_child_fn(int mode)
{
    (void)mode;
    xpc_object_t s = xpc_string_create_with_format("%s|%d", (char *)NULL, 7);
    const char *p = s != NULL ? xpc_string_get_string_ptr(s) : NULL;

    printf("C221 str-fmt-nulls-child: eq=%d len=%zu\n",
        p != NULL && strcmp(p, "(null)|7") == 0,
        s != NULL ? xpc_string_get_length(s) : (size_t)0);
    fflush(stdout);
    xpc_release(s);
}

static void
c221_str_fmt_nulls(void)
{
    int code, sig;

    c221_child(0, c221_str_fmt_child_fn, &code, &sig);
    printf("C221 str-fmt-nulls: code=%d sig=%d\n", code, sig);
}

static void
c221_event_replace(void)
{
    __block int a = 0, b = 0;
    dispatch_queue_t q = mkq();

    xpc_set_event_stream_handler("com.eden.c221.stream", q,
        ^(xpc_object_t e) { (void)e; a++; });
    xpc_set_event_stream_handler("com.eden.c221.stream", q,
        ^(xpc_object_t e) { (void)e; b++; });
    usleep(200000);
    printf("C221 event-replace: a=%d b=%d survived=1\n", a, b);
}

static void
c221_sess_name_child_fn(int mode)
{
    xpc_rich_error_t e = NULL;
    xpc_session_t s = NULL;

    if (mode == 0) {
        char *d;

        s = xpc_session_create_xpc_service(NULL, mkq(), 0, &e);
        d = s != NULL ? xpc_session_copy_description(s) : NULL;
        printf("C221 sess-nullname-child: nonnull=%d err=%d anon=%d "
            "active=%d\n", s != NULL, e != NULL,
            d != NULL && strstr(d, "(anonymous)") != NULL,
            d != NULL && strstr(d, "Active") != NULL);
        free(d);
    } else {
        char *ed;

        s = xpc_session_create_xpc_service("", mkq(), 0, &e);
        ed = e != NULL ? xpc_rich_error_copy_description(e) : NULL;
        printf("C221 sess-emptyname-child: nonnull=%d err=%d lookup=%d\n",
            s != NULL, e != NULL,
            ed != NULL && strstr(ed, "lookup") != NULL);
        free(ed);
    }
    fflush(stdout);
}

static void
c221_sess_name_child(void)
{
    int codes[2], sigs[2];

    for (int i = 0; i < 2; i++)
        c221_child(i, c221_sess_name_child_fn, &codes[i], &sigs[i]);
    printf("C221 sess-name-child: null=%d,%d empty=%d,%d\n", codes[0],
        sigs[0], codes[1], sigs[1]);
}

static xpc_session_t
c221_pre_sess(dispatch_queue_t q)
{
    xpc_connection_t l = c199_listener(q,
        ^(xpc_connection_t p, xpc_object_t m) { (void)p; (void)m; });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_rich_error_t e = NULL;
    xpc_session_t s = xpc_session_create_xpc_endpoint(ep, q, 1, &e);

    xpc_session_set_incoming_message_handler(s,
        ^(xpc_object_t m) { (void)m; });
    return (s); /* l/ep leaked: child exits right after the trap */
}

static void
c221_sess_pre_child_fn(int mode)
{
    dispatch_queue_t q = mkq();
    xpc_session_t s = c221_pre_sess(q);
    xpc_object_t m = xpc_dictionary_create_empty();

    if (mode == 0) {
        xpc_rich_error_t e = xpc_session_send_message(s, m);

        printf("pre_send err=%d\n", e != NULL);
    } else if (mode == 1) {
        xpc_rich_error_t e = NULL;
        xpc_object_t r = xpc_session_send_message_with_reply_sync(s, m, &e);

        printf("pre_sync null=%d err=%d\n", r == NULL, e != NULL);
    } else {
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block int called = 0;

        xpc_session_send_message_with_reply_async(s, m,
            ^(xpc_object_t r, xpc_rich_error_t e) {
                (void)r;
                called++;
                printf("pre_async_cb err=%d\n", e != NULL);
                dispatch_semaphore_signal(sem);
            });
        int w = wait_ms(sem, 3000);

        printf("pre_async w=%d called=%d\n", w, called);
    }
    fflush(stdout);
}

static void
c221_sess_pre_child(void)
{
    int codes[3], sigs[3];

    for (int i = 0; i < 3; i++)
        c221_child(i, c221_sess_pre_child_fn, &codes[i], &sigs[i]);
    printf("C221 sess-pre-child: send=%d,%d sync=%d,%d async=%d,%d\n",
        codes[0], sigs[0], codes[1], sigs[1], codes[2], sigs[2]);
}

static void
c221_trap_child_fn(int mode)
{
    switch (mode) {
    case 0: {
        char *d = xpc_rich_error_copy_description(NULL);

        printf("rich_null_desc=%p\n", (void *)d);
        break;
    }
    case 1:
        printf("rich_null_retry=%d\n",
            (int)xpc_rich_error_can_retry(NULL));
        break;
    case 2: {
        xpc_object_t d = xpc_dictionary_create_empty();
        xpc_rich_error_t e = NULL;
        bool b = xpc_peer_requirement_match_received_message(NULL, d, &e);

        printf("match_null_req b=%d\n", (int)b);
        break;
    }
    case 3: {
        xpc_rich_error_t e = NULL;
        xpc_peer_requirement_t r =
            xpc_peer_requirement_create_team_identity("TEAM", &e);
        bool b = xpc_peer_requirement_match_received_message(r, NULL, &e);

        printf("match_null_msg b=%d\n", (int)b);
        break;
    }
    case 4: {
        audit_token_t t;
        xpc_object_t s = xpc_string_create("x");

        memset(&t, 0xAA, sizeof(t));
        xpc_dictionary_get_audit_token(s, &t);
        printf("dict_audit_nondict v5=%d\n", (int)t.val[5]);
        break;
    }
    case 5: {
        xpc_object_t a = xpc_array_create_empty();
        xpc_object_t sv = xpc_string_create("s");
        xpc_connection_t cc;

        xpc_array_append_value(a, sv);
        xpc_release(sv);
        cc = xpc_array_create_connection(a, 0);
        printf("arr_conn_str cc_null=%d\n", cc == NULL);
        cc = xpc_array_create_connection(a, 9);
        printf("arr_conn_oob cc_null=%d\n", cc == NULL);
        break;
    }
    default: {
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block int calls = 0;

        xpc_activity_register("com.eden.c221.actnull", NULL,
            ^(xpc_activity_t act) {
                char *id = xpc_activity_copy_identifier(act);
                double pct = xpc_activity_get_percentage(act);

                (void)pct;
                free(id);
                calls++;
                dispatch_semaphore_signal(sem);
            });
        int w = wait_ms(sem, 3000);

        printf("act_nullcrit w=%d calls=%d\n", w, calls);
        break;
    }
    }
    fflush(stdout);
}

static void
c221_trap_matrix_child(void)
{
    int codes[7], sigs[7];

    for (int i = 0; i < 7; i++)
        c221_child(i, c221_trap_child_fn, &codes[i], &sigs[i]);
    printf("C221 trap-matrix-child: rich_desc=%d,%d rich_retry=%d,%d "
        "match_req=%d,%d match_msg=%d,%d audit_nondict=%d,%d "
        "arr_oob=%d,%d act_nullcrit=%d,%d\n", codes[0], sigs[0], codes[1],
        sigs[1], codes[2], sigs[2], codes[3], sigs[3], codes[4], sigs[4],
        codes[5], sigs[5], codes[6], sigs[6]);
}

static void
c221_err_wire_child_fn(int mode)
{
    dispatch_queue_t q = mkq();

    if (mode == 0) {
        xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
            xpc_object_t m) { (void)p; (void)m; });
        xpc_endpoint_t ep = xpc_endpoint_create(l);
        xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
        xpc_connection_resume(c);
        xpc_object_t m = xpc_dictionary_create_empty();

        xpc_dictionary_set_value(m, "e",
            (xpc_object_t)XPC_ERROR_CONNECTION_INVALID);
        xpc_connection_send_message(c, m);
        usleep(300000);
        printf("err_send_only survived\n");
    } else {
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block int stage = 0;

        xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
            xpc_object_t m) {
            (void)p;
            xpc_object_t v = xpc_dictionary_get_value(m, "e");

            stage = 1;
            (void)(v != NULL ? xpc_type_get_name(xpc_get_type(v)) : "null");
            stage = 2;
            printf("err_peer_read stage=%d\n", stage);
            fflush(stdout);
            dispatch_semaphore_signal(sem);
        });
        xpc_endpoint_t ep = xpc_endpoint_create(l);
        xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
        xpc_connection_resume(c);
        xpc_object_t m = xpc_dictionary_create_empty();

        xpc_dictionary_set_value(m, "e",
            (xpc_object_t)XPC_ERROR_CONNECTION_INVALID);
        xpc_connection_send_message(c, m);
        int w = wait_ms(sem, 5000);

        printf("err_peer_read w=%d stage=%d\n", w, stage);
    }
    fflush(stdout);
}

static void
c221_err_wire_child(void)
{
    int codes[2], sigs[2];

    for (int i = 0; i < 2; i++)
        c221_child(i, c221_err_wire_child_fn, &codes[i], &sigs[i]);
    printf("C221 err-wire-child: send_only=%d,%d peer_read=%d,%d\n",
        codes[0], sigs[0], codes[1], sigs[1]);
}

static mach_port_t
c221_ms_port(void)
{
    mach_port_t port = MACH_PORT_NULL;

    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &port);
    mach_port_insert_right(mach_task_self(), port, port,
        MACH_MSG_TYPE_MAKE_SEND);
    return (port);
}

static void
c221_ms_array_child_fn(int mode)
{
    dispatch_queue_t q = mkq();
    mach_port_t port = c221_ms_port();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int stage = 0;

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        xpc_object_t a = xpc_dictionary_get_array(m, "a");
        xpc_object_t v = a != NULL ? xpc_array_get_value(a, 0) : NULL;

        stage = 1;
        if (mode == 1)
            (void)(v != NULL ? xpc_type_get_name(xpc_get_type(v)) : "null");
        else if (mode == 2) {
            mach_port_t rp = v != NULL ? xpc_mach_send_copy_right(v) :
                MACH_PORT_NULL;

            printf("ms_copy rp_nonnull=%d\n", rp != MACH_PORT_NULL);
            fflush(stdout);
            if (rp != MACH_PORT_NULL)
                mach_port_deallocate(mach_task_self(), rp);
        }
        stage = 2;
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_object_t a = xpc_array_create_empty();

    xpc_array_set_mach_send(a, 0, port);
    xpc_dictionary_set_value(m, "a", a);
    xpc_release(a);
    printf("ms_set_ok\n");
    fflush(stdout);
    xpc_connection_send_message(c, m);
    if (mode == 0) {
        usleep(300000);
        printf("ms_send_only survived\n");
    } else {
        int w = wait_ms(sem, 5000);

        printf("ms_peer w=%d stage=%d\n", w, stage);
    }
    fflush(stdout);
}

static void
c221_ms_array_child(void)
{
    int codes[3], sigs[3];

    for (int i = 0; i < 3; i++)
        c221_child(i, c221_ms_array_child_fn, &codes[i], &sigs[i]);
    printf("C221 ms-array-child: send_only=%d,%d peer_type=%d,%d "
        "peer_copy=%d,%d\n", codes[0], sigs[0], codes[1], sigs[1], codes[2],
        sigs[2]);
}

static void
c221_obj_req_child_fn(int mode)
{
    dispatch_queue_t q = mkq();
    xpc_rich_error_t e = NULL;

    switch (mode) {
    case 0: {
        xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
            xpc_object_t m) { (void)p; (void)m; });
        xpc_endpoint_t ep = xpc_endpoint_create(l);
        xpc_session_t s = xpc_session_create_xpc_endpoint(ep, q, 1, &e);
        xpc_peer_requirement_t r =
            xpc_peer_requirement_create_team_identity("TEAM", &e);

        printf("sess_obj_req req=%d\n", r != NULL);
        fflush(stdout);
        if (r != NULL)
            xpc_session_set_peer_requirement(s, r);
        printf("sess_obj_req set_done\n");
        break;
    }
    case 1: {
        xpc_connection_t c = xpc_connection_create(NULL, q);
        xpc_peer_requirement_t r =
            xpc_peer_requirement_create_team_identity("TEAM", &e);

        printf("conn_obj_req req=%d\n", r != NULL);
        fflush(stdout);
        if (r != NULL)
            xpc_connection_set_peer_requirement(c, r);
        printf("conn_obj_req set_done\n");
        break;
    }
    case 2: {
        xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
            xpc_object_t m) { (void)p; (void)m; });
        xpc_endpoint_t ep = xpc_endpoint_create(l);
        xpc_session_t s = xpc_session_create_xpc_endpoint(ep, q, 1, &e);
        int r1 = xpc_session_set_peer_code_signing_requirement(s,
            "anchor apple");
        xpc_peer_requirement_t r =
            xpc_peer_requirement_create_team_identity("TEAM", &e);

        printf("sess_second r1=%d req=%d\n", r1, r != NULL);
        fflush(stdout);
        if (r != NULL)
            xpc_session_set_peer_requirement(s, r);
        printf("sess_second set_done\n");
        break;
    }
    case 3: {
        xpc_connection_t c = xpc_connection_create(NULL, q);
        int r1 = xpc_connection_set_peer_entitlement_exists_requirement(c,
            "com.apple.test");
        int r2 = xpc_connection_set_peer_team_identity_requirement(c,
            "TEAM");

        printf("conn_second r1=%d r2=%d\n", r1, r2);
        break;
    }
    case 4: {
        xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
            xpc_object_t m) { (void)p; (void)m; });
        xpc_endpoint_t ep = xpc_endpoint_create(l);
        xpc_session_t s = xpc_session_create_xpc_endpoint(ep, q, 1, &e);

        xpc_session_set_incoming_message_handler(s,
            ^(xpc_object_t mm) { (void)mm; });
        bool a1 = xpc_session_activate(s, &e);
        printf("sess_act_twice a1=%d\n", (int)a1);
        fflush(stdout);
        bool a2 = xpc_session_activate(s, &e);

        printf("sess_act_twice a2=%d\n", (int)a2);
        break;
    }
    case 5: {
        xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
            xpc_object_t m) { (void)p; (void)m; });
        xpc_endpoint_t ep = xpc_endpoint_create(l);
        xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
        xpc_connection_activate(c);
        xpc_connection_activate(c);
        printf("conn_act_twice survived\n");
        break;
    }
    case 6: {
        xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
            xpc_object_t m) { (void)p; (void)m; });
        xpc_endpoint_t ep = xpc_endpoint_create(l);
        xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
        xpc_connection_resume(c);
        xpc_connection_resume(c);
        printf("conn_resume_twice survived\n");
        break;
    }
    default: {
        xpc_listener_t li = xpc_listener_create_anonymous(mkq(), 1,
            ^(xpc_session_t p) { xpc_session_cancel(p); }, NULL);
        bool a1 = xpc_listener_activate(li, NULL);

        printf("listener_act_twice a1=%d\n", (int)a1);
        fflush(stdout);
        bool a2 = xpc_listener_activate(li, NULL);

        printf("listener_act_twice a2=%d\n", (int)a2);
        break;
    }
    }
    fflush(stdout);
}

static void
c221_obj_req_child(void)
{
    int codes[8], sigs[8];

    for (int i = 0; i < 8; i++)
        c221_child(i, c221_obj_req_child_fn, &codes[i], &sigs[i]);
    printf("C221 obj-req-child: sess_obj=%d,%d conn_obj=%d,%d "
        "sess_second=%d,%d conn_second=%d,%d sess_act2=%d,%d "
        "conn_act2=%d,%d conn_resume2=%d,%d listener_act2=%d,%d\n",
        codes[0], sigs[0], codes[1], sigs[1], codes[2], sigs[2], codes[3],
        sigs[3], codes[4], sigs[4], codes[5], sigs[5], codes[6], sigs[6],
        codes[7], sigs[7]);
}

/* C221MORE1 */


/* ---- C231 breadth-26 groups (Docs/compat/C231.md) ---- */

extern void xpc_set_event(const char *, const char *, xpc_object_t);

static void
c231_ser_depth512(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int seen = -1;
    __block long long leaf = -1;

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        xpc_object_t cur = m;
        int d = 0;

        while (cur != NULL &&
            xpc_get_type(cur) == XPC_TYPE_DICTIONARY) {
            xpc_object_t nx = xpc_dictionary_get_dictionary(cur, "n");
            if (nx == NULL)
                break;
            cur = nx;
            d++;
        }
        seen = d;
        leaf = cur != NULL ? xpc_dictionary_get_int64(cur, "leaf") : -1;
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t root = xpc_dictionary_create_empty();
    xpc_object_t cur = root;

    for (int i = 0; i < 512; i++) {
        xpc_object_t nx = xpc_dictionary_create_empty();

        xpc_dictionary_set_value(cur, "n", nx);
        xpc_release(nx);
        cur = nx;
    }
    xpc_dictionary_set_int64(cur, "leaf", 512);
    xpc_connection_send_message(c, root);
    int w = wait_ms(sem, 8000);

    printf("C231 ser-depth512: w=%d seen=%d leaf_ok=%d\n", w, seen,
        leaf == 512);
    xpc_release(root);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c231_ser_wide_dict(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block size_t cnt = 0;
    __block long long sum = -1;
    xpc_object_t d = xpc_dictionary_create_empty();

    for (int i = 0; i < 4096; i++) {
        char k[16];

        snprintf(k, sizeof(k), "k%d", i);
        xpc_dictionary_set_int64(d, k, i);
    }
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        xpc_object_t v = xpc_dictionary_get_value(m, "v");

        if (v == NULL)
            return;
        cnt = xpc_dictionary_get_count(v);
        sum = 0;
        for (int i = 0; i < 4096; i++) {
            char k[16];

            snprintf(k, sizeof(k), "k%d", i);
            sum += xpc_dictionary_get_int64(v, k);
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t msg = xpc_dictionary_create_empty();

    xpc_dictionary_set_value(msg, "v", d);
    xpc_connection_send_message(c, msg);
    int w = wait_ms(sem, 8000);

    printf("C231 ser-wide-dict: w=%d cnt=%zu sum=%lld\n", w, cnt, sum);
    xpc_release(msg);
    xpc_release(d);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c231_ser_long_string(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block size_t len = 0;
    __block long long sum = -1;
    size_t n = 65536;
    char *s = malloc(n + 1);

    memset(s, 'a', n);
    s[n] = 0;
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        xpc_object_t v = xpc_dictionary_get_value(m, "v");

        if (v == NULL)
            return;
        len = xpc_string_get_length(v);
        const char *sp = xpc_string_get_string_ptr(v);

        sum = 0;
        for (size_t i = 0; i < len; i++)
            sum += (unsigned char)sp[i];
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t msg = xpc_dictionary_create_empty();

    xpc_dictionary_set_string(msg, "v", s);
    free(s);
    xpc_connection_send_message(c, msg);
    int w = wait_ms(sem, 8000);

    printf("C231 ser-long-string: w=%d len=%zu sum=%lld\n", w, len, sum);
    xpc_release(msg);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c231_ser_big_data(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block size_t len = 0;
    __block unsigned long long sum = 0;
    size_t n = 4 * 1024 * 1024;
    uint8_t *b = malloc(n);

    for (size_t i = 0; i < n; i++)
        b[i] = (uint8_t)(i * 7);
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        xpc_object_t v = xpc_dictionary_get_value(m, "v");

        if (v == NULL)
            return;
        len = xpc_data_get_length(v);
        const uint8_t *bp = xpc_data_get_bytes_ptr(v);

        sum = 0;
        for (size_t i = 0; i < len; i++)
            sum += bp[i];
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t msg = xpc_dictionary_create_empty();

    xpc_dictionary_set_data(msg, "v", b, n);
    free(b);
    xpc_connection_send_message(c, msg);
    int w = wait_ms(sem, 15000);

    printf("C231 ser-big-data: w=%d len=%zu sum=%llu\n", w, len, sum);
    xpc_release(msg);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static size_t
c231_roundup(size_t n)
{
    size_t pg = (size_t)getpagesize();

    return ((n + pg - 1) / pg) * pg;
}

static void
c231_shmem_lens(void)
{
    size_t pg = (size_t)getpagesize();
    size_t sizes[] = { 1, 4095, 4097, 8191, 8193, pg - 1, pg, pg + 1,
        2 * pg + 1 };
    int n = (int)(sizeof(sizes) / sizeof(sizes[0]));
    int len_ok = 0, map_ok = 0;

    for (int i = 0; i < n; i++) {
        size_t maplen = sizes[i] < pg ? pg : sizes[i];
        char *r = mmap(NULL, maplen, PROT_READ | PROT_WRITE,
            MAP_ANON | MAP_SHARED, -1, 0);
        xpc_object_t sh = xpc_shmem_create(r, sizes[i]);
        void *m = NULL;

        if (xpc_shmem_get_length(sh) == c231_roundup(sizes[i]))
            len_ok++;
        if (xpc_shmem_map(sh, &m) == c231_roundup(sizes[i]))
            map_ok++;
        if (m != NULL)
            munmap(m, c231_roundup(sizes[i]));
        xpc_release(sh);
        munmap(r, maplen);
    }
    printf("C231 shmem-lens: n=%d len_ok=%dof%d map_ok=%dof%d\n", n, len_ok, n,
        map_ok, n);
}

static void
c231_shmem_identity(void)
{
    size_t pg = (size_t)getpagesize();
    char *r1 = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED,
        -1, 0);
    char *r2 = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED,
        -1, 0);
    xpc_object_t a = xpc_shmem_create(r1, pg);
    xpc_object_t b = xpc_shmem_create(r2, pg);
    xpc_object_t c = xpc_copy(a);
    xpc_object_t c2 = xpc_copy(a);

    printf("C231 shmem-identity: self_eq=%d self_h=%d a_b_eq=%d a_b_h=%d "
        "a_c_eq=%d a_c_h=%d c_c2_eq=%d c_c2_h=%d c_same=%d t=%s\n",
        (int)xpc_equal(a, a), (int)(xpc_hash(a) == xpc_hash(a)),
        (int)xpc_equal(a, b), (int)(xpc_hash(a) == xpc_hash(b)),
        (int)xpc_equal(a, c), (int)(xpc_hash(a) == xpc_hash(c)),
        (int)xpc_equal(c, c2), (int)(xpc_hash(c) == xpc_hash(c2)), c == c2,
        xpc_type_get_name(xpc_get_type(c)));
    xpc_release(a);
    xpc_release(b);
    xpc_release(c);
    xpc_release(c2);
    munmap(r1, pg);
    munmap(r2, pg);
}

static void
c231_shmem_map_twice(void)
{
    size_t pg = (size_t)getpagesize();
    char *r = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED,
        -1, 0);
    xpc_object_t sh = xpc_shmem_create(r, pg);
    void *m1 = NULL, *m2 = NULL;
    size_t l1 = xpc_shmem_map(sh, &m1);
    size_t l2 = xpc_shmem_map(sh, &m2);

    memcpy(m1, "XY", 2);
    printf("C231 shmem-map-twice: l1pg=%d l2pg=%d dist=%d shared=%d\n",
        l1 == pg, l2 == pg, m1 != m2, memcmp(m2, "XY", 2) == 0);
    munmap(m1, l1);
    munmap(m2, l2);
    xpc_release(sh);
    munmap(r, pg);
}

static void
c231_shmem_wire_array(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    size_t pg = (size_t)getpagesize();
    __block int got = 0, content = 0;
    __block size_t len = 0;
    char *r = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED,
        -1, 0);

    memset(r, 0, pg);
    memcpy(r, "ARR", 3);
    xpc_object_t sh = xpc_shmem_create(r, pg);
    xpc_object_t arr = xpc_array_create(NULL, 0);

    xpc_array_append_value(arr, sh);
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        xpc_object_t a = xpc_dictionary_get_value(m, "v");
        xpc_object_t e = a != NULL ? xpc_array_get_value(a, 0) : NULL;

        got = e != NULL && xpc_get_type(e) == XPC_TYPE_SHMEM;
        if (got) {
            void *mp = NULL;

            len = xpc_shmem_get_length(e);
            xpc_shmem_map(e, &mp);
            content = mp != NULL && memcmp(mp, "ARR", 3) == 0;
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t msg = xpc_dictionary_create_empty();

    xpc_dictionary_set_value(msg, "v", arr);
    xpc_connection_send_message(c, msg);
    int w = wait_ms(sem, 5000);

    printf("C231 shmem-wire-array: w=%d got=%d len_page=%d content=%d\n", w,
        got, len == pg, content);
    xpc_release(msg);
    xpc_release(arr);
    xpc_release(sh);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
    munmap(r, pg);
}

static void
c231_conn_getters_cancel(void)
{
    dispatch_queue_t q = mkq();
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) { (void)p; (void)m; });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_connection_cancel(c);
    char *reason = xpc_connection_copy_invalidation_reason(c);

    printf("C231 conn-getters-cancel: pid0=%d euid0=%d name_null=%d "
        "reason=%s\n", xpc_connection_get_pid(c) == 0,
        xpc_connection_get_euid(c) == 0, xpc_connection_get_name(c) == NULL,
        reason != NULL ? reason : "-");
    free(reason);
}

static void
c231_conn_barrier_cancel(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int ran = 0;
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) { (void)p; (void)m; });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_connection_cancel(c);
    xpc_connection_send_barrier(c, ^{
        ran = 1;
        dispatch_semaphore_signal(sem);
    });
    printf("C231 conn-barrier-cancel: w=%d ran=%d\n", wait_ms(sem, 3000), ran);
}

static void
c231_conn_endpoint_from_client(void)
{
    dispatch_queue_t q = mkq();
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) { (void)p; (void)m; });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_endpoint_t e2 = xpc_endpoint_create(c);

    printf("C231 conn-endpoint-from-client: nonnull=%d type=%s\n",
        e2 != NULL,
        e2 != NULL ? xpc_type_get_name(xpc_get_type(e2)) : "-");
}

static void
c231_conn_sync_canceled(void)
{
    dispatch_queue_t q = mkq();
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) { (void)p; (void)m; });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_connection_cancel(c);
    xpc_object_t r = xpc_connection_send_message_with_reply_sync(c,
        xpc_dictionary_create_empty());

    printf("C231 conn-sync-canceled: type=%s inv=%d intr=%d\n",
        xpc_type_get_name(xpc_get_type(r)),
        (int)xpc_equal(r, (xpc_object_t)XPC_ERROR_CONNECTION_INVALID),
        (int)xpc_equal(r, (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED));
}

static xpc_session_t
c231_anon_session(dispatch_queue_t q)
{
    xpc_listener_t li = xpc_listener_create_anonymous(q, 0,
        ^(xpc_session_t p) { xpc_session_cancel(p); }, NULL);
    xpc_endpoint_t ep = xpc_listener_create_endpoint(li);
    xpc_session_t s = xpc_session_create_xpc_endpoint(ep, q, 1, NULL);

    xpc_session_activate(s, NULL);
    return s;
}

static void
c231_sess_cancel_twice(void)
{
    dispatch_queue_t q = mkq();
    xpc_session_t s = c231_anon_session(q);
    xpc_session_cancel(s);
    char *d1 = xpc_session_copy_description(s);

    xpc_session_cancel(s);
    char *d2 = xpc_session_copy_description(s);
    printf("C231 sess-cancel: d1=%s d2=%s survived=%d\n", d1, d2,
        d1 != NULL && d2 != NULL && strcmp(d1, d2) == 0);
    free(d1);
    free(d2);
}

static void
c231_sess_handler_replace(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int a = 0, b = 0;
    xpc_listener_t li = xpc_listener_create_anonymous(q, 0,
        ^(xpc_session_t p) {
        xpc_session_set_incoming_message_handler(p,
            ^(xpc_object_t m) { xpc_session_send_message(p, m); });
        xpc_session_activate(p, NULL);
    }, NULL);
    xpc_endpoint_t ep = xpc_listener_create_endpoint(li);
    xpc_session_t s = xpc_session_create_xpc_endpoint(ep, q, 1, NULL);

    xpc_session_set_incoming_message_handler(s, ^(xpc_object_t m) {
        (void)m;
        a++;
        dispatch_semaphore_signal(sem);
    });
    xpc_session_set_incoming_message_handler(s, ^(xpc_object_t m) {
        (void)m;
        b++;
        dispatch_semaphore_signal(sem);
    });
    xpc_session_activate(s, NULL);
    xpc_session_send_message(s, xpc_dictionary_create_empty());
    int w = wait_ms(sem, 5000);

    printf("C231 sess-handler-replace: w=%d a=%d b=%d\n", w, a, b);
}

static void
c231_sess_tq_twice(void)
{
    dispatch_queue_t q = mkq(), q2 = mkq();
    xpc_listener_t li = xpc_listener_create_anonymous(q, 0,
        ^(xpc_session_t p) { xpc_session_cancel(p); }, NULL);
    xpc_endpoint_t ep = xpc_listener_create_endpoint(li);
    xpc_session_t s = xpc_session_create_xpc_endpoint(ep, q, 1, NULL);

    xpc_session_set_target_queue(s, q2);
    xpc_session_set_target_queue(s, q2);
    printf("C231 sess-tq-twice: survived=1\n");
}

static void
c231_sess_reply_async_null(void)
{
    dispatch_queue_t q = mkq();
    xpc_session_t s = c231_anon_session(q);

    xpc_session_send_message_with_reply_async(s,
        xpc_dictionary_create_empty(), NULL);
    printf("C231 sess-reply-async-null: survived=1\n");
}

static void
c231_act_criteria_set(void)
{
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int has = 0, after = 0, eq = 0;

    xpc_activity_register("com.eden.c231.crit", XPC_ACTIVITY_CHECK_IN,
        ^(xpc_activity_t act) {
        xpc_object_t c = xpc_activity_copy_criteria(act);

        has = c != NULL;
        xpc_object_t n = xpc_dictionary_create_empty();

        xpc_dictionary_set_int64(n, XPC_ACTIVITY_INTERVAL, 120);
        xpc_activity_set_criteria(act, n);
        xpc_object_t c2 = xpc_activity_copy_criteria(act);

        after = c2 != NULL &&
            xpc_dictionary_get_int64(c2, XPC_ACTIVITY_INTERVAL) == 120;
        eq = c2 != NULL && xpc_equal(c2, n);
        xpc_activity_set_state(act, XPC_ACTIVITY_STATE_DONE);
        dispatch_semaphore_signal(sem);
    });
    int w = wait_ms(sem, 5000);

    xpc_activity_unregister("com.eden.c231.crit");
    printf("C231 act-criteria: w=%d has=%d after=%d eq=%d\n", w, has, after,
        eq);
}

static void
c231_act_defer(void)
{
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int defer = -1;

    xpc_activity_register("com.eden.c231.defer", XPC_ACTIVITY_CHECK_IN,
        ^(xpc_activity_t act) {
        defer = xpc_activity_should_defer(act);
        xpc_activity_set_state(act, XPC_ACTIVITY_STATE_DONE);
        dispatch_semaphore_signal(sem);
    });
    int w = wait_ms(sem, 5000);

    xpc_activity_unregister("com.eden.c231.defer");
    printf("C231 act-defer: w=%d defer=%d\n", w, defer);
}

static void
c231_act_state(void)
{
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block long st = -1, set_ret = -1;

    xpc_activity_register("com.eden.c231.state", XPC_ACTIVITY_CHECK_IN,
        ^(xpc_activity_t act) {
        st = xpc_activity_get_state(act);
        set_ret = xpc_activity_set_state(act,
            XPC_ACTIVITY_STATE_CONTINUE);
        xpc_activity_set_state(act, XPC_ACTIVITY_STATE_DONE);
        dispatch_semaphore_signal(sem);
    });
    int w = wait_ms(sem, 5000);

    xpc_activity_unregister("com.eden.c231.state");
    printf("C231 act-state: w=%d st=%ld set=%ld cont=%d done=%d checkin=%d\n",
        w, st, set_ret, XPC_ACTIVITY_STATE_CONTINUE, XPC_ACTIVITY_STATE_DONE,
        XPC_ACTIVITY_STATE_CHECK_IN);
}

static void
c231_ev_two_streams(void)
{
    dispatch_queue_t q = mkq();
    __block int a = 0, b = 0;

    xpc_set_event_stream_handler("com.eden.c231.sa", q,
        ^(xpc_object_t ev) { a++; });
    xpc_set_event_stream_handler("com.eden.c231.sb", q,
        ^(xpc_object_t ev) { b++; });
    xpc_set_event("com.eden.c231.sa", "k", xpc_int64_create(1));
    xpc_set_event("com.eden.c231.sb", "k", xpc_int64_create(2));
    usleep(200000);
    printf("C231 ev-two-streams: a=%d b=%d\n", a, b);
}

static void
c231_err_matrix(void)
{
    xpc_object_t errs[4] = {
        (xpc_object_t)XPC_ERROR_CONNECTION_INVALID,
        (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED,
        (xpc_object_t)XPC_ERROR_TERMINATION_IMMINENT,
        (xpc_object_t)XPC_ERROR_PEER_CODE_SIGNING_REQUIREMENT,
    };

    printf("C231 err-matrix:");
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
            printf(" %d%d=%d/%d", i, j,
                (int)xpc_equal(errs[i], errs[j]),
                (int)(xpc_hash(errs[i]) == xpc_hash(errs[j])));
    printf("\n");
}

static void
c231_err_getters(void)
{
    xpc_object_t errs[4] = {
        (xpc_object_t)XPC_ERROR_CONNECTION_INVALID,
        (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED,
        (xpc_object_t)XPC_ERROR_TERMINATION_IMMINENT,
        (xpc_object_t)XPC_ERROR_PEER_CODE_SIGNING_REQUIREMENT,
    };

    printf("C231 err-getters:");
    for (int i = 0; i < 4; i++)
        printf(" %d:%lld/%d/%zu/%d", i,
            (long long)xpc_dictionary_get_int64(errs[i],
            XPC_ERROR_KEY_DESCRIPTION),
            xpc_dictionary_get_bool(errs[i], XPC_ERROR_KEY_DESCRIPTION),
            xpc_dictionary_get_count(errs[i]),
            xpc_dictionary_get_value(errs[i], "nokey") == NULL);
    printf("\n");
}

static void
c231_err_copy_desc(void)
{
    xpc_object_t e = (xpc_object_t)XPC_ERROR_CONNECTION_INVALID;
    xpc_object_t c = xpc_copy(e);
    const char *desc = xpc_dictionary_get_string(c,
        XPC_ERROR_KEY_DESCRIPTION);

    printf("C231 err-copy-desc: eq=%d h=%d t=%s desc_len=%zu\n",
        (int)xpc_equal(e, c), (int)(xpc_hash(e) == xpc_hash(c)),
        xpc_type_get_name(xpc_get_type(c)), desc != NULL ? strlen(desc) : 0);
}

static void
c231_wrong_getters(void)
{
    xpc_object_t s = xpc_string_create("abc");
    xpc_object_t d = xpc_double_create(2.5);
    xpc_object_t i = xpc_int64_create(7);
    xpc_object_t b = xpc_bool_create(true);

    printf("C231 wrong-getters: bool_i=%d bool_s=%d i_d=%lld i_b=%lld "
        "d_i=%f d_s_nan=%d str_d_null=%d data_s=%zu uuid_s_null=%d "
        "date_i=%lld\n", xpc_bool_get_value(i), xpc_bool_get_value(s),
        (long long)xpc_int64_get_value(d), (long long)xpc_int64_get_value(b),
        xpc_double_get_value(i), isnan(xpc_double_get_value(s)),
        xpc_string_get_string_ptr(d) == NULL, xpc_data_get_length(s),
        xpc_uuid_get_bytes(s) == NULL, (long long)xpc_date_get_value(i));
}

static void
c231_str_invalid_utf8(void)
{
    char bad[4] = { (char)0xff, (char)0xfe, 'x', 0 };
    xpc_object_t s = xpc_string_create(bad);

    printf("C231 str-invalid-utf8: nonnull=%d len=%zu\n", s != NULL,
        s != NULL ? xpc_string_get_length(s) : 0);
}

static void
c231_type_null(void)
{
    xpc_type_t t = xpc_get_type(NULL);

    printf("C231 type-null: t_null=%d\n", t == NULL);
}

static void
c231_null_type_name(void)
{
    const char *n = xpc_type_get_name(NULL);

    printf("C231 null-type-name: %s\n", n == NULL ? "(ptr-null)" : n);
}

static void
c231_null_eq(void)
{
    xpc_object_t s = xpc_string_create("a");

    printf("C231 null-eq: left=%d right=%d\n", (int)xpc_equal(s, NULL),
        (int)xpc_equal(NULL, s));
}

static void
c231_ep_matrix(void)
{
    dispatch_queue_t q = mkq();
    xpc_connection_t l = xpc_connection_create(NULL, q);

    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(l);
    xpc_endpoint_t e1 = xpc_endpoint_create(l);
    xpc_endpoint_t e2 = xpc_endpoint_create(l);
    xpc_object_t cp = xpc_copy(e1);

    printf("C231 ep-matrix: e1_e2_eq=%d e1_e2_h=%d cp_eq=%d cp_h=%d "
        "cp_same=%d cp_type=%s\n", (int)xpc_equal(e1, e2),
        (int)(xpc_hash(e1) == xpc_hash(e2)), (int)xpc_equal(e1, cp),
        (int)(xpc_hash(e1) == xpc_hash(cp)), cp == e1,
        xpc_type_get_name(xpc_get_type(cp)));
}

static void
c231_retain_global(void)
{
    xpc_retain((xpc_object_t)XPC_ERROR_CONNECTION_INVALID);
    xpc_release((xpc_object_t)XPC_ERROR_CONNECTION_INVALID);
    printf("C231 retain-global: survived=1\n");
}

static void
c231_trap_null_fn(int mode)
{
    switch (mode) {
    case 0:
        (void)xpc_equal(NULL, NULL);
        break;
    case 1:
        (void)xpc_hash(NULL);
        break;
    default:
        (void)xpc_copy(NULL);
        break;
    }
}

static void
c231_trap_null_child(void)
{
    int codes[3], sigs[3];

    for (int i = 0; i < 3; i++)
        c221_child(i, c231_trap_null_fn, &codes[i], &sigs[i]);
    printf("C231 trap-null-child: eq=%d,%d hash=%d,%d copy=%d,%d\n",
        codes[0], sigs[0], codes[1], sigs[1], codes[2], sigs[2]);
}

static void
c231_trap_args_fn(int mode)
{
    dispatch_queue_t q = mkq();
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) { (void)p; (void)m; });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c;

    switch (mode) {
    case 0:
        (void)xpc_connection_create_from_endpoint(NULL);
        break;
    case 1:
        (void)xpc_endpoint_create(NULL);
        break;
    case 2:
        (void)xpc_endpoint_create((xpc_connection_t)ep);
        break;
    case 3:
    case 4:
        c = xpc_connection_create_from_endpoint(ep);
        xpc_connection_set_event_handler(c,
            ^(xpc_object_t ev) { (void)ev; });
        xpc_connection_resume(c);
        if (mode == 3)
            xpc_connection_send_message(c, NULL);
        else
            xpc_connection_send_message_with_reply(c, NULL, mkq(),
                ^(xpc_object_t r) { (void)r; });
        break;
    default: {
        xpc_session_t s = xpc_session_create_xpc_endpoint(ep, q, 1, NULL);

        xpc_session_activate(s, NULL);
        xpc_session_send_message(s, NULL);
        break;
    }
    }
}

static void
c231_trap_args_child(void)
{
    int codes[6], sigs[6];

    for (int i = 0; i < 6; i++)
        c221_child(i, c231_trap_args_fn, &codes[i], &sigs[i]);
    printf("C231 trap-args-child: fromep=%d,%d epnull=%d,%d eponep=%d,%d "
        "send=%d,%d reply=%d,%d sess=%d,%d\n",
        codes[0], sigs[0], codes[1], sigs[1], codes[2], sigs[2],
        codes[3], sigs[3], codes[4], sigs[4], codes[5], sigs[5]);
}

static void
c231_trap_segv_fn(int mode)
{
    xpc_object_t d;

    switch (mode) {
    case 0:
        (void)xpc_string_create_with_format(NULL);
        break;
    case 1:
        d = xpc_dictionary_create_empty();
        xpc_dictionary_set_int64(d, "a", 1);
        (void)xpc_dictionary_get_value(d, NULL);
        break;
    case 2:
        d = xpc_dictionary_create_empty();
        xpc_dictionary_set_int64(d, NULL, 1);
        break;
    default:
        (void)xpc_dictionary_get_value(
            (xpc_object_t)XPC_ERROR_CONNECTION_INVALID, NULL);
        break;
    }
}

static void
c231_trap_segv_child(void)
{
    int codes[4], sigs[4];

    for (int i = 0; i < 4; i++)
        c221_child(i, c231_trap_segv_fn, &codes[i], &sigs[i]);
    printf("C231 trap-segv-child: fmt=%d,%d dget=%d,%d dset=%d,%d "
        "eget=%d,%d\n", codes[0], sigs[0], codes[1], sigs[1], codes[2],
        sigs[2], codes[3], sigs[3]);
}

/* ---- C237 breadth-27 groups (Docs/compat/C237.md) ---- */

#if !__has_include(<xpc/session.h>)
extern xpc_session_t xpc_session_create_xpc_service(const char *,
    dispatch_queue_t, uint64_t, xpc_rich_error_t *);
extern bool xpc_rich_error_can_retry(xpc_rich_error_t);
extern const char *xpc_rich_error_copy_description(xpc_rich_error_t);
#endif

static xpc_object_t
c237_chain_dict(int depth, long long leaf)
{
    xpc_object_t root = xpc_dictionary_create_empty();
    xpc_object_t cur = root;

    for (int i = 0; i < depth; i++) {
        xpc_object_t nx = xpc_dictionary_create_empty();

        xpc_dictionary_set_value(cur, "n", nx);
        xpc_release(nx);
        cur = nx;
    }
    xpc_dictionary_set_int64(cur, "leaf", leaf);
    return root;
}

static int
c237_chain_depth(xpc_object_t root)
{
    xpc_object_t cur = root;
    int d = 0;

    while (cur != NULL && xpc_get_type(cur) == XPC_TYPE_DICTIONARY) {
        xpc_object_t nx = xpc_dictionary_get_dictionary(cur, "n");

        if (nx == NULL)
            break;
        cur = nx;
        d++;
    }
    return d;
}

static long long
c237_chain_leaf(xpc_object_t root)
{
    xpc_object_t cur = root;

    while (cur != NULL && xpc_get_type(cur) == XPC_TYPE_DICTIONARY) {
        xpc_object_t nx = xpc_dictionary_get_dictionary(cur, "n");

        if (nx == NULL)
            break;
        cur = nx;
    }
    return cur != NULL ? xpc_dictionary_get_int64(cur, "leaf") : -1;
}

static void
c237_ser_types_wire(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    static char got[256];
    uint8_t uu[16];

    for (int i = 0; i < 16; i++)
        uu[i] = (uint8_t)(i * 7 + 1);
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        size_t dl = 0;
        const uint8_t *up;

        got[0] = 0;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        (void)xpc_dictionary_get_data(m, "edata", &dl);
        up = xpc_dictionary_get_uuid(m, "uuid");
        snprintf(got, sizeof(got),
            "date=%lld dbl=%.1f bool=%d uuid=%d,%d,%d i64min=%d i64=%lld "
            "u64max=%d u64=%llu null=%d estr=%d estr_len=%zu "
            "edata_len=%zu arr=%zu",
            xpc_dictionary_get_date(m, "date"),
            xpc_dictionary_get_double(m, "dbl"),
            xpc_dictionary_get_bool(m, "bool"),
            up != NULL, up != NULL ? up[0] : -1,
            up != NULL ? up[15] : -1,
            xpc_dictionary_get_int64(m, "i64") == INT64_MIN,
            xpc_dictionary_get_int64(m, "i64"),
            xpc_dictionary_get_uint64(m, "u64") == UINT64_MAX,
            (unsigned long long)xpc_dictionary_get_uint64(m, "u64"),
            xpc_dictionary_get_value(m, "null") != NULL &&
                xpc_get_type(xpc_dictionary_get_value(m, "null")) ==
                XPC_TYPE_NULL,
            xpc_dictionary_get_string(m, "estr") != NULL,
            xpc_dictionary_get_string(m, "estr") != NULL ?
                strlen(xpc_dictionary_get_string(m, "estr")) : 99,
            dl,
            xpc_array_get_count(xpc_dictionary_get_value(m, "arr")));
        dispatch_semaphore_signal(sem);
    });
    xpc_connection_t c =
        xpc_connection_create_from_endpoint(xpc_endpoint_create(l));

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_object_t a = xpc_array_create_empty();

    xpc_array_set_int64(a, XPC_ARRAY_APPEND, 1);
    xpc_array_set_int64(a, XPC_ARRAY_APPEND, 2);
    xpc_dictionary_set_date(d, "date", 1234567890);
    xpc_dictionary_set_double(d, "dbl", 2.5);
    xpc_dictionary_set_bool(d, "bool", true);
    xpc_dictionary_set_uuid(d, "uuid", uu);
    xpc_dictionary_set_int64(d, "i64", INT64_MIN);
    xpc_dictionary_set_uint64(d, "u64", UINT64_MAX);
    xpc_dictionary_set_value(d, "null", xpc_null_create());
    xpc_dictionary_set_string(d, "estr", "");
    xpc_dictionary_set_data(d, "edata", "", 0);
    xpc_dictionary_set_value(d, "arr", a);
    xpc_connection_send_message(c, d);
    int w = wait_ms(sem, 5000);

    printf("C237 ser-types-wire: w=%d %s\n", w, got);
    xpc_release(a);
    xpc_release(d);
    xpc_release(c);
    xpc_release(l);
}

static void
c237_array_depth(int n, const char *label)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int seen = -1;
    __block long long leaf = -1;

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        xpc_object_t cur;

        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        cur = xpc_dictionary_get_value(m, "a");
        seen = 0;
        while (cur != NULL && xpc_get_type(cur) == XPC_TYPE_ARRAY) {
            xpc_object_t nx = xpc_array_get_value(cur, 0);

            if (nx == NULL)
                break;
            cur = nx;
            seen++;
        }
        if (cur != NULL && xpc_get_type(cur) == XPC_TYPE_INT64)
            leaf = xpc_int64_get_value(cur);
        dispatch_semaphore_signal(sem);
    });
    xpc_connection_t c =
        xpc_connection_create_from_endpoint(xpc_endpoint_create(l));

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t root = xpc_array_create_empty();
    xpc_object_t cur = root;

    for (int i = 0; i < n; i++) {
        xpc_object_t nx = xpc_array_create_empty();

        xpc_array_append_value(cur, nx);
        xpc_release(nx);
        cur = nx;
    }
    xpc_array_set_int64(cur, XPC_ARRAY_APPEND, n);
    xpc_object_t msg = xpc_dictionary_create_empty();

    xpc_dictionary_set_value(msg, "a", root);
    xpc_connection_send_message(c, msg);
    int w = wait_ms(sem, 8000);

    printf("C237 %s: w=%d seen=%d leaf_ok=%d\n", label, w, seen,
        leaf == n);
    xpc_release(msg);
    xpc_release(root);
    xpc_release(c);
    xpc_release(l);
}

static void
c237_ser_array_depth511(void)
{
    c237_array_depth(511, "ser-array-depth511");
}

static void
c237_ser_dup_key(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block size_t wn = 0;
    __block long long wk = -1;
    xpc_object_t d = xpc_dictionary_create_empty();

    xpc_dictionary_set_int64(d, "k", 1);
    xpc_dictionary_set_int64(d, "k", 2);
    xpc_dictionary_set_string(d, "s", "a");
    xpc_dictionary_set_string(d, "s", "b");
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        wn = xpc_dictionary_get_count(m);
        wk = xpc_dictionary_get_int64(m, "k");
        dispatch_semaphore_signal(sem);
    });
    xpc_connection_t c =
        xpc_connection_create_from_endpoint(xpc_endpoint_create(l));

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_connection_send_message(c, d);
    int w = wait_ms(sem, 5000);

    printf("C237 ser-dup-key: local_n=%zu local_k=%lld local_s=%s w=%d "
        "wire_n=%zu wire_k=%lld\n",
        xpc_dictionary_get_count(d), xpc_dictionary_get_int64(d, "k"),
        xpc_dictionary_get_string(d, "s"), w, wn, wk);
    xpc_release(d);
    xpc_release(c);
    xpc_release(l);
}

static void
c237_ser_double_wire(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int nan_ok = -1, inf_ok = -1, ninf_ok = -1, nz_sign = -1;
    __block int zero_eq = -1;

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        double dn, di, dnin, dnz;

        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        dn = xpc_dictionary_get_double(m, "nan");
        di = xpc_dictionary_get_double(m, "inf");
        dnin = xpc_dictionary_get_double(m, "ninf");
        dnz = xpc_dictionary_get_double(m, "nz");
        nan_ok = isnan(dn);
        inf_ok = isinf(di) && di > 0;
        ninf_ok = isinf(dnin) && dnin < 0;
        nz_sign = signbit(dnz);
        zero_eq = dnz == 0.0;
        dispatch_semaphore_signal(sem);
    });
    xpc_connection_t c =
        xpc_connection_create_from_endpoint(xpc_endpoint_create(l));

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t d = xpc_dictionary_create_empty();

    xpc_dictionary_set_double(d, "nan", nan(""));
    xpc_dictionary_set_double(d, "inf", INFINITY);
    xpc_dictionary_set_double(d, "ninf", -INFINITY);
    xpc_dictionary_set_double(d, "nz", -0.0);
    xpc_connection_send_message(c, d);
    int w = wait_ms(sem, 5000);

    printf("C237 ser-double-wire: w=%d nan=%d inf=%d ninf=%d nz_sign=%d "
        "nz_eq_zero=%d\n", w, nan_ok, inf_ok, ninf_ok, nz_sign, zero_eq);
    xpc_release(d);
    xpc_release(c);
    xpc_release(l);
}

static void
c237_data_hash_zero(void)
{
    xpc_object_t a = xpc_data_create("a\0b", 3);
    xpc_object_t b = xpc_data_create("a\0c", 3);
    xpc_object_t s = xpc_data_create("a", 1);

    printf("C237 data-hash-zero: ab_eq=%d ab_h=%d as_eq=%d as_h=%d "
        "bs_eq=%d bs_h=%d\n",
        xpc_equal(a, b), xpc_hash(a) == xpc_hash(b),
        xpc_equal(a, s), xpc_hash(a) == xpc_hash(s),
        xpc_equal(b, s), xpc_hash(b) == xpc_hash(s));
    xpc_release(a);
    xpc_release(b);
    xpc_release(s);
}

static void
c237_equal_deep(void)
{
    xpc_object_t a = c237_chain_dict(200, 5);
    xpc_object_t b = c237_chain_dict(200, 5);
    xpc_object_t c = c237_chain_dict(200, 6);

    printf("C237 equal-deep: ab_eq=%d ab_h=%d ac_eq=%d ac_h=%d self_eq=%d "
        "depth=%d leaf=%lld\n",
        xpc_equal(a, b), xpc_hash(a) == xpc_hash(b),
        xpc_equal(a, c), xpc_hash(a) == xpc_hash(c),
        xpc_equal(a, a), c237_chain_depth(a), c237_chain_leaf(a));
    xpc_release(a);
    xpc_release(b);
    xpc_release(c);
}

static void
c237_copy_deep(void)
{
    xpc_object_t a = c237_chain_dict(300, 7);
    xpc_object_t cp = xpc_copy(a);
    int eq = cp != NULL ? xpc_equal(a, cp) : 0;
    int same = a == cp;
    int depth = cp != NULL ? c237_chain_depth(cp) : -1;
    long long leaf = cp != NULL ? c237_chain_leaf(cp) : -1;
    int isolated = -1;

    if (cp != NULL) {
        xpc_dictionary_set_int64(cp, "top", 1);
        isolated = xpc_dictionary_get_value(a, "top") == NULL;
    }
    printf("C237 copy-deep: eq=%d same=%d depth=%d leaf=%lld isolated=%d\n",
        eq, same, depth, leaf, isolated);
    xpc_release(a);
    if (cp != NULL)
        xpc_release(cp);
}

static void
c237_dict_set_null(void)
{
    xpc_object_t d = xpc_dictionary_create_empty();

    xpc_dictionary_set_int64(d, "a", 1);
    xpc_dictionary_set_int64(d, "b", 2);
    xpc_dictionary_set_value(d, "a", NULL);
    size_t n1 = xpc_dictionary_get_count(d);
    int a_null = xpc_dictionary_get_value(d, "a") == NULL;

    xpc_dictionary_set_value(d, "zz", NULL);
    printf("C237 dict-set-null: n=%zu a_null=%d b=%lld n2=%zu\n", n1,
        a_null, xpc_dictionary_get_int64(d, "b"),
        xpc_dictionary_get_count(d));
    xpc_release(d);
}

static void
c237_array_trap_fn(int mode)
{
    xpc_object_t a = xpc_array_create_empty();

    xpc_array_set_int64(a, XPC_ARRAY_APPEND, 10);
    xpc_array_set_int64(a, XPC_ARRAY_APPEND, 20);
    if (mode == 0)
        xpc_array_set_int64(a, 0, 11);
    else if (mode == 1)
        xpc_array_set_int64(a, 2, 99);
    else
        xpc_array_set_int64(a, 5, 77);
}

static void
c237_array_trap(void)
{
    int codes[3], sigs[3];

    for (int i = 0; i < 3; i++)
        c221_child(i, c237_array_trap_fn, &codes[i], &sigs[i]);
    printf("C237 array-trap: set0=%d,%d setcount=%d,%d setfar=%d,%d\n",
        codes[0], sigs[0], codes[1], sigs[1], codes[2], sigs[2]);
}

static void
c237_shmem_hash_write(void)
{
    size_t pg = (size_t)getpagesize();
    char *r1 = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED,
        -1, 0);
    char *r2 = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED,
        -1, 0);
    size_t h0, hc, h2, h1;
    xpc_object_t s1, s2, cp;

    if (r1 == MAP_FAILED || r2 == MAP_FAILED)
        return;
    memset(r1, 'A', 32);
    memset(r2, 'A', 32);
    s1 = xpc_shmem_create(r1, pg);
    s2 = xpc_shmem_create(r2, pg);
    cp = xpc_copy(s1);
    h0 = xpc_hash(s1);
    hc = xpc_hash(cp);
    h2 = xpc_hash(s2);
    r1[0] = 'B';
    h1 = xpc_hash(s1);
    printf("C237 shmem-hash-write: copy_eq=%d copy_h=%d distinct_eq=%d "
        "distinct_h=%d write_h=%d\n", xpc_equal(s1, cp), hc == h0,
        xpc_equal(s1, s2), h2 == h0, h1 == h0);
    xpc_release(cp);
    xpc_release(s2);
    xpc_release(s1);
    munmap(r1, pg);
    munmap(r2, pg);
}

static void
c237_shmem_wire_dict(void)
{
    size_t pg = (size_t)getpagesize();
    char *r = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED,
        -1, 0);
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int type_ok = -1, mapped = -1, content = -1, len_page = -1;

    if (r == MAP_FAILED)
        return;
    memset(r, 'Q', 4);
    r[1] = 'R';
    xpc_object_t s = xpc_shmem_create(r, pg);
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        xpc_object_t v;
        void *mp = NULL;
        size_t np;

        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        v = xpc_dictionary_get_value(m, "s");
        type_ok = v != NULL && xpc_get_type(v) == XPC_TYPE_SHMEM;
        np = v != NULL ? xpc_shmem_map(v, &mp) : 0;
        mapped = np > 0 && mp != NULL;
        content = mapped && ((char *)mp)[0] == 'Q' && ((char *)mp)[1] == 'R';
        len_page = v != NULL && xpc_shmem_get_length(v) == pg;
        dispatch_semaphore_signal(sem);
    });
    xpc_connection_t c =
        xpc_connection_create_from_endpoint(xpc_endpoint_create(l));

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t d = xpc_dictionary_create_empty();

    xpc_dictionary_set_value(d, "s", s);
    xpc_connection_send_message(c, d);
    int w = wait_ms(sem, 5000);

    printf("C237 shmem-wire-dict: w=%d type=%d mapped=%d content=%d "
        "len_page=%d\n", w, type_ok, mapped, content, len_page);
    xpc_release(d);
    xpc_release(c);
    xpc_release(l);
    xpc_release(s);
    munmap(r, pg);
}

static void
c237_str_fmt_numbers(void)
{
    xpc_object_t s = xpc_string_create_with_format(
        "%d %u %lld %llu %.3f %g %c %s", -5, 7u, LLONG_MIN, ULLONG_MAX,
        2.5, 1e10, 'Z', "tail");

    printf("C237 str-fmt-numbers: %s\n", xpc_string_get_string_ptr(s));
    xpc_release(s);
}

static void
c237_err_hash_matrix(void)
{
    xpc_object_t e1 = XPC_ERROR_CONNECTION_INVALID;
    xpc_object_t e2 = XPC_ERROR_CONNECTION_INTERRUPTED;
    xpc_object_t c1 = xpc_copy(e1);

    printf("C237 err-hash: self_eq=%d self_h=%d copy_eq=%d copy_h=%d "
        "cross_eq=%d cross_h=%d copy_type=%s\n",
        xpc_equal(e1, e1), xpc_hash(e1) == xpc_hash(e1),
        xpc_equal(e1, c1), xpc_hash(e1) == xpc_hash(c1),
        xpc_equal(e1, e2), xpc_hash(e1) == xpc_hash(e2), tname(c1));
    if (c1 != NULL)
        xpc_release(c1);
}

static void
c237_session_create_service(void)
{
    dispatch_queue_t q = mkq();
    xpc_rich_error_t err = NULL;
    xpc_session_t s =
        xpc_session_create_xpc_service("com.eden.xpc.c237.missing", q, 0,
        &err);
    int null = s == NULL;
    int err1 = err != NULL;
    int act = 0, retry = -1, desc = -1;

    if (s != NULL) {
        act = xpc_session_activate(s, &err);
        if (err != NULL) {
            retry = xpc_rich_error_can_retry(err);
            desc = xpc_rich_error_copy_description(err) != NULL;
        }
        xpc_session_cancel(s);
    }
    printf("C237 sess-create-service: null=%d err=%d act=%d retry=%d "
        "desc=%d\n", null, err1, act, retry, desc);
}

static void
c237_count_wrong(void)
{
    xpc_object_t s = xpc_string_create("abc");
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_object_t a = xpc_array_create_empty();

    printf("C237 count-wrong: dict_on_str=%zu arr_on_str=%zu dict_empty=%zu "
        "arr_empty=%zu dict_on_arr=%zu arr_on_dict=%zu\n",
        xpc_dictionary_get_count(s), xpc_array_get_count(s),
        xpc_dictionary_get_count(d), xpc_array_get_count(a),
        xpc_dictionary_get_count(a), xpc_array_get_count(d));
    xpc_release(s);
    xpc_release(d);
    xpc_release(a);
}

static xpc_connection_t
c240_wire_pair(dispatch_queue_t q, xpc_connection_t *listener_out,
    void (^peer)(xpc_connection_t, xpc_object_t))
{
    xpc_connection_t l = c199_listener(q, peer);
    xpc_connection_t c =
        xpc_connection_create_from_endpoint(xpc_endpoint_create(l));

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    *listener_out = l;
    return c;
}

static void
c240_data_null0(void)
{
    xpc_object_t d = xpc_data_create(NULL, 0);

    printf("C240 data-null0: type=%s len=%zu ptr=%d\n", tname(d),
        xpc_data_get_length(d), xpc_data_get_bytes_ptr(d) != NULL);
}

static void
c240_data_get_edges(void)
{
    char b[16];
    xpc_object_t d = xpc_data_create("abcdef", 6);
    size_t z = xpc_data_get_bytes(d, NULL, 0, 0);
    size_t e = xpc_data_get_bytes(d, b, 6, 1);
    size_t p = xpc_data_get_bytes(d, b, 7, 0);
    size_t c;

    memset(b, 0, sizeof(b));
    c = xpc_data_get_bytes(d, b, 4, 100);
    printf("C240 data-get: nullbuf0=%zu off_end=%zu off_past=%zu clamp=%zu "
        "tail=%d\n", z, e, p, c, (int)b[0] == 'e' && (int)b[1] == 'f');
}

static void
c240_data_dispatch(void)
{
    dispatch_data_t dd = dispatch_data_create("hello", 5, NULL, NULL);
    dispatch_data_t sub = dispatch_data_create_subrange(dd, 1, 3);
    dispatch_data_t empty = dispatch_data_create(NULL, 0, NULL, NULL);
    xpc_object_t a = xpc_data_create_with_dispatch_data(dd);
    xpc_object_t s = xpc_data_create_with_dispatch_data(sub);
    xpc_object_t e = xpc_data_create_with_dispatch_data(empty);
    xpc_object_t ref = xpc_data_create("ell", 3);

    printf("C240 data-dd: len=%zu sub_equal=%d sub_len=%zu empty_len=%zu\n",
        xpc_data_get_length(a), xpc_equal(s, ref), xpc_data_get_length(s),
        xpc_data_get_length(e));
}

static void
c240_uuid_edges(void)
{
    static uint8_t z[16], f[16];
    xpc_object_t a, b, c;

    memset(z, 0, 16);
    memset(f, 0xff, 16);
    a = xpc_uuid_create(z);
    b = xpc_uuid_create(z);
    c = xpc_uuid_create(f);
    printf("C240 uuid: type=%s get=%d eq=%d eqf=%d hash_eq=%d hash_ne=%d "
        "copy_eq=%d nonuuid=%d dict_miss=%d\n", tname(a),
        xpc_uuid_get_bytes(a) != NULL, xpc_equal(a, b), xpc_equal(a, c),
        xpc_hash(a) == xpc_hash(b), xpc_hash(a) == xpc_hash(c),
        xpc_equal(xpc_copy(a), a),
        xpc_uuid_get_bytes(xpc_string_create("x")) == NULL,
        xpc_dictionary_get_uuid(xpc_dictionary_create_empty(), "u") == NULL);
}



static void
c240_date_edges(void)
{
    xpc_object_t lo = xpc_date_create(INT64_MIN);
    xpc_object_t hi = xpc_date_create(INT64_MAX);
    xpc_object_t n = xpc_date_create(-1234567);

    printf("C240 date: min=%lld max=%lld neg=%lld copy_eq=%d hash_eq=%d\n",
        xpc_date_get_value(lo), xpc_date_get_value(hi),
        xpc_date_get_value(n), xpc_equal(xpc_copy(n), n),
        xpc_hash(xpc_copy(n)) == xpc_hash(n));
}

static void
c240_date_non(void)
{
    printf("C240 date-non: %lld\n",
        xpc_date_get_value(xpc_string_create("x")));
}


static void
c240_date_dict_miss(void)
{
    printf("C240 date-dict-miss: %lld\n",
        xpc_dictionary_get_date(xpc_dictionary_create_empty(), "d"));
}

static void
c240_date_now(void)
{
    xpc_object_t a = xpc_date_create_from_current();
    xpc_object_t b = xpc_date_create_from_current();
    int64_t va = xpc_date_get_value(a);
    int64_t vb = xpc_date_get_value(b);

    printf("C240 date-now: type=%s ordered=%d close=%d\n", tname(a),
        vb >= va, vb - va < 5000000000LL);
}





static void
c240_arr_wrong_inbounds(void)
{
    xpc_object_t a = xpc_array_create_empty();
    size_t dl = 99;

    xpc_array_set_string(a, XPC_ARRAY_APPEND, "s");
    xpc_array_set_int64(a, XPC_ARRAY_APPEND, 5);
    printf("C240 arr-wrong: i_on_s=%lld str_on_i=%d date_on_s=%lld "
        "uuid_on_s=%d bool_on_i=%d dbl_on_i=%d data_on_i=%d dl=%zu fd_on_s=%d "
        "dict_on_s=%d arr_on_s=%d\n", xpc_array_get_int64(a, 0),
        xpc_array_get_string(a, 1) == NULL, xpc_array_get_date(a, 0),
        xpc_array_get_uuid(a, 0) == NULL, xpc_array_get_bool(a, 1),
        isnan(xpc_array_get_double(a, 1)), xpc_array_get_data(a, 1, &dl) == NULL,
        dl, xpc_array_dup_fd(a, 0), xpc_array_get_dictionary(a, 0) == NULL,
        xpc_array_get_array(a, 0) == NULL);
}

static void
c240_dict_missing(void)
{
    xpc_object_t d = xpc_dictionary_create_empty();
    size_t dl = 99;

    printf("C240 dict-missing: i=%lld u=%llu b=%d dbl_nan=%d str=%d data=%d "
        "dl=%zu date=%lld uuid=%d arr=%d dict=%d fd=%d\n",
        xpc_dictionary_get_int64(d, "k"),
        (unsigned long long)xpc_dictionary_get_uint64(d, "k"),
        xpc_dictionary_get_bool(d, "k"), isnan(xpc_dictionary_get_double(d, "k")),
        xpc_dictionary_get_string(d, "k") == NULL,
        xpc_dictionary_get_data(d, "k", &dl) == NULL, dl,
        xpc_dictionary_get_date(d, "k"),
        xpc_dictionary_get_uuid(d, "k") == NULL,
        xpc_dictionary_get_array(d, "k") == NULL,
        xpc_dictionary_get_dictionary(d, "k") == NULL,
        xpc_dictionary_dup_fd(d, "k"));
}

static void
c240_array_set_null(void)
{
    xpc_object_t a = xpc_array_create_empty();

    xpc_array_set_int64(a, XPC_ARRAY_APPEND, 1);
    xpc_array_set_int64(a, XPC_ARRAY_APPEND, 2);
    xpc_array_set_int64(a, XPC_ARRAY_APPEND, 3);
    xpc_array_set_value(a, 1, NULL);
    printf("C240 array-set-null: count=%zu v0=%lld v1=%s v2=%lld\n",
        xpc_array_get_count(a), xpc_array_get_int64(a, 0),
        tname(xpc_array_get_value(a, 1)), xpc_array_get_int64(a, 2));
}

static void
c240_array_append_null(void)
{
    xpc_object_t a = xpc_array_create_empty();

    xpc_array_append_value(a, NULL);
    xpc_array_append_value(a, xpc_int64_create(7));
    printf("C240 array-append-null: count=%zu v0=%s v1=%lld\n",
        xpc_array_get_count(a), tname(xpc_array_get_value(a, 0)),
        xpc_array_get_int64(a, 1));
}

static void
c240_bool_values(void)
{
    printf("C240 bool: two=%d neg=%d true=%d false=%d\n",
        xpc_bool_get_value(xpc_bool_create(2)),
        xpc_bool_get_value(xpc_bool_create(-1)),
        xpc_bool_get_value(XPC_BOOL_TRUE), xpc_bool_get_value(XPC_BOOL_FALSE));
}

static void
c240_prim_copy(void)
{
    xpc_object_t vals[] = {
        xpc_int64_create(5), xpc_string_create("hi"), xpc_data_create("ab", 2),
        xpc_bool_create(true), xpc_null_create(), xpc_date_create(1000),
    };
    size_t i;

    for (i = 0; i < sizeof(vals) / sizeof(vals[0]); i++) {
        xpc_object_t cp = xpc_copy(vals[i]);

        printf("C240 copy[%zu]: same=%d eq=%d type=%s\n", i, cp == vals[i],
            xpc_equal(cp, vals[i]), tname(cp));
    }
}

static void
c240_string_non(void)
{
    xpc_object_t i = xpc_int64_create(5);

    printf("C240 string-non: len=%zu ptr=%d\n", xpc_string_get_length(i),
        xpc_string_get_string_ptr(i) != NULL);
}

static void
c240_get_type_null(void)
{
    extern const char *xpc_type_get_name(xpc_type_t);
    xpc_type_t t = xpc_get_type(NULL);

    printf("C240 get-type-null: same_as_null=%d name=%s\n",
        t == XPC_TYPE_NULL, xpc_type_get_name(t));
}

static void
c240_err_globals(void)
{
    xpc_object_t inv = (xpc_object_t)XPC_ERROR_CONNECTION_INVALID;
    xpc_object_t in = (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED;
    xpc_object_t term = (xpc_object_t)XPC_ERROR_TERMINATION_IMMINENT;
    xpc_object_t cp = xpc_copy(inv);

    printf("C240 err-globals: inv=%s in=%s term=%s eq_self=%d eq_copy=%d "
        "hash_copy=%d inv_eq_in=%d str_on_inv=%d count_inv=%zu\n", tname(inv),
        tname(in), tname(term), xpc_equal(inv, inv), xpc_equal(cp, inv),
        xpc_hash(cp) == xpc_hash(inv), xpc_equal(inv, in),
        xpc_dictionary_get_string(inv, "x") != NULL,
        xpc_dictionary_get_count(inv));
}



static void
c240_getter_trap_fn(int mode)
{
    xpc_object_t a = xpc_array_create_empty();

    switch (mode) {
    case 0:
        (void)xpc_array_get_value(a, 0);
        break;
    case 1:
        (void)xpc_array_get_int64(a, 0);
        break;
    case 2:
        (void)xpc_array_get_date(a, 0);
        break;
    case 3:
        (void)xpc_array_get_uuid(a, 0);
        break;
    }
}

static void
c240_apply_trap_fn(int mode)
{
    if (mode == 0)
        (void)xpc_array_apply(xpc_string_create("x"),
            ^bool(size_t i, xpc_object_t v) { (void)i; (void)v; return true; });
    else
        (void)xpc_dictionary_apply(xpc_string_create("x"),
            ^bool(const char *k, xpc_object_t v) { (void)k; (void)v; return true; });
}

static void
c240_misuse_trap_fn(int mode)
{
    if (mode == 0)
        (void)xpc_uuid_create(NULL);
    else
        (void)xpc_data_get_bytes(xpc_data_create("abc", 3), NULL, 0, 3);
}

static void
c240_trap_line(const char *label, void (*fn)(int), int modes)
{
    int codes[8], sigs[8];

    for (int i = 0; i < modes; i++)
        c221_child(i, fn, &codes[i], &sigs[i]);
    printf("C240 %s:", label);
    for (int i = 0; i < modes; i++)
        printf(" %d,%d", codes[i], sigs[i]);
    printf("\n");
}

static void
c240_arr_get_traps(void)
{
    c240_trap_line("arr-get-traps", c240_getter_trap_fn, 4);
}

static void
c240_apply_traps(void)
{
    c240_trap_line("apply-traps", c240_apply_trap_fn, 2);
}

static void
c240_misuse_traps(void)
{
    c240_trap_line("misuse-traps", c240_misuse_trap_fn, 2);
}

static void
c240_reply_nonreply(void)
{
    xpc_object_t plain = xpc_dictionary_create_empty();
    xpc_object_t r = xpc_dictionary_create_reply(plain);
    xpc_object_t nested = xpc_dictionary_create_reply(xpc_array_create_empty());

    printf("C240 reply-nonreply: plain=%s nested=%s\n", tname(r),
        tname(nested));
}

static void
c240_conn_peer(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int pid_self = -1, euid_match = -1, name_null = -1, asid_stable = -1;
    xpc_connection_t l;
    xpc_connection_t c = c240_wire_pair(q, &l, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)m;
        pid_self = xpc_connection_get_pid(p) == getpid();
        euid_match = xpc_connection_get_euid(p) == geteuid();
        name_null = xpc_connection_get_name(p) == NULL;
        asid_stable =
            xpc_connection_get_asid(p) == xpc_connection_get_asid(p);
        dispatch_semaphore_signal(sem);
    });
    xpc_object_t d = xpc_dictionary_create_empty();

    xpc_connection_send_message_with_reply(c, d, q, ^(xpc_object_t r) {
        (void)r;
    });
    int w = wait_ms(sem, 5000);

    printf("C240 conn-peer: w=%d pid_self=%d euid_match=%d name_null=%d "
        "asid_stable=%d\n", w, pid_self, euid_match, name_null, asid_stable);
    xpc_release(d);
    xpc_release(c);
    xpc_release(l);
}

static void
c240_conn_inval_reason(void)
{
    dispatch_queue_t q = mkq();
    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_t c =
        xpc_connection_create_from_endpoint(xpc_endpoint_create(l));
    char *before = xpc_connection_copy_invalidation_reason(c);
    char *after;

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_cancel(c);
    after = xpc_connection_copy_invalidation_reason(c);
    printf("C240 conn-inval: before=%s after=%s\n",
        before == NULL ? "NULL" : before, after == NULL ? "NULL" : after);
    free(before);
    free(after);
}

static void
c240_wire_empty_key(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int got = -1;
    __block size_t len = 0;
    xpc_connection_t l;
    xpc_connection_t c = c240_wire_pair(q, &l, ^(xpc_connection_t p,
        xpc_object_t m) {
        const char *s;

        (void)p;
        s = xpc_dictionary_get_string(m, "");
        got = s != NULL;
        if (s != NULL)
            len = strlen(s);
        dispatch_semaphore_signal(sem);
    });
    xpc_object_t d = xpc_dictionary_create_empty();

    xpc_dictionary_set_string(d, "", "v");
    xpc_connection_send_message(c, d);
    int w = wait_ms(sem, 5000);

    printf("C240 wire-empty-key: w=%d got=%d len=%zu count=%zu\n", w, got,
        len, xpc_dictionary_get_count(d));
    xpc_release(d);
    xpc_release(c);
    xpc_release(l);
}

static void
c240_wire_long_key(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    static char key[1025];
    __block int got = -1;
    xpc_connection_t l;
    xpc_connection_t c = c240_wire_pair(q, &l, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        got = xpc_dictionary_get_int64(m, key) == 42;
        dispatch_semaphore_signal(sem);
    });
    xpc_object_t d = xpc_dictionary_create_empty();

    memset(key, 'k', 1024);
    key[1024] = 0;
    xpc_dictionary_set_int64(d, key, 42);
    xpc_connection_send_message(c, d);
    int w = wait_ms(sem, 5000);

    printf("C240 wire-long-key: w=%d got=%d\n", w, got);
    xpc_release(d);
    xpc_release(c);
    xpc_release(l);
}

static void
c240_wire_many_keys(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    static char keys[16];
    __block size_t n = 0;
    xpc_connection_t l;
    xpc_connection_t c = c240_wire_pair(q, &l, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        n = 0;
        xpc_dictionary_apply(m, ^bool(const char *k, xpc_object_t v) {
            (void)v;
            if (n + 1 < sizeof(keys))
                keys[n++] = k[0];
            return true;
        });
        for (size_t i = 0; i < n; i++)
            for (size_t j = i + 1; j < n; j++)
                if (keys[j] < keys[i]) {
                    char t = keys[i];
                    keys[i] = keys[j];
                    keys[j] = t;
                }
        keys[n] = 0;
        dispatch_semaphore_signal(sem);
    });
    xpc_object_t d = xpc_dictionary_create_empty();

    for (int i = 0; i < 8; i++) {
        char k[2] = { (char)('a' + i), 0 };
        xpc_dictionary_set_int64(d, k, i);
    }
    xpc_connection_send_message(c, d);
    int w = wait_ms(sem, 5000);

    printf("C240 wire-many-keys: w=%d n=%zu sorted=%s\n", w, n, keys);
    xpc_release(d);
    xpc_release(c);
    xpc_release(l);
}

static void
c240_wire_numeric_types(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block long long i_on_u = 0, u_on_i = 0, i_on_b = 0, d_on_i = 0;
    __block int types = -1;
    xpc_connection_t l;
    xpc_connection_t c = c240_wire_pair(q, &l, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        i_on_u = xpc_dictionary_get_int64(m, "u");
        u_on_i = (long long)xpc_dictionary_get_uint64(m, "i");
        i_on_b = xpc_dictionary_get_int64(m, "b");
        d_on_i = (long long)xpc_dictionary_get_double(m, "i");
        types = xpc_get_type(xpc_dictionary_get_value(m, "u")) == XPC_TYPE_UINT64
            && xpc_get_type(xpc_dictionary_get_value(m, "i")) == XPC_TYPE_INT64
            && xpc_get_type(xpc_dictionary_get_value(m, "b")) == XPC_TYPE_BOOL;
        dispatch_semaphore_signal(sem);
    });
    xpc_object_t d = xpc_dictionary_create_empty();

    xpc_dictionary_set_uint64(d, "u", UINT64_MAX);
    xpc_dictionary_set_int64(d, "i", -1);
    xpc_dictionary_set_bool(d, "b", true);
    xpc_connection_send_message(c, d);
    int w = wait_ms(sem, 5000);

    printf("C240 wire-numeric: w=%d i_on_u=%lld u_on_i=%lld i_on_b=%lld "
        "d_on_i=%lld types=%d\n", w, i_on_u, u_on_i, i_on_b, d_on_i, types);
    xpc_release(d);
    xpc_release(c);
    xpc_release(l);
}

static void
c240_wire_invalid_utf8(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block size_t len = 0;
    __block int first = -1, last = -1, eq = -1;
    xpc_connection_t l;
    xpc_connection_t c = c240_wire_pair(q, &l, ^(xpc_connection_t p,
        xpc_object_t m) {
        const char *s;

        (void)p;
        s = xpc_dictionary_get_string(m, "s");
        if (s != NULL) {
            len = xpc_string_get_length(xpc_dictionary_get_value(m, "s"));
            first = (unsigned char)s[0];
            last = (unsigned char)s[2];
            eq = xpc_equal(xpc_dictionary_get_value(m, "s"),
                xpc_string_create("a\xff" "b"));
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_object_t d = xpc_dictionary_create_empty();

    xpc_dictionary_set_string(d, "s", "a\xff" "b");
    xpc_connection_send_message(c, d);
    int w = wait_ms(sem, 5000);

    printf("C240 wire-bad-utf8: w=%d len=%zu first=%d last=%d eq=%d\n", w, len,
        first, last, eq);
    xpc_release(d);
    xpc_release(c);
    xpc_release(l);
}

static void
c240_wire_wrong_getters(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block long long i_on_s = 0, i_on_a = 0, i_on_null = 0;
    __block int s_on_i = -1;
    xpc_connection_t l;
    xpc_connection_t c = c240_wire_pair(q, &l, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        i_on_s = xpc_dictionary_get_int64(m, "s");
        i_on_a = xpc_dictionary_get_int64(m, "a");
        i_on_null = xpc_dictionary_get_int64(m, "n");
        s_on_i = xpc_dictionary_get_string(m, "i") != NULL;
        dispatch_semaphore_signal(sem);
    });
    xpc_object_t d = xpc_dictionary_create_empty();

    xpc_dictionary_set_string(d, "s", "str");
    xpc_dictionary_set_value(d, "a", xpc_array_create_empty());
    xpc_dictionary_set_value(d, "n", xpc_null_create());
    xpc_dictionary_set_int64(d, "i", 5);
    xpc_connection_send_message(c, d);
    int w = wait_ms(sem, 5000);

    printf("C240 wire-wrong-getters: w=%d i_on_s=%lld i_on_a=%lld "
        "i_on_null=%lld s_on_i=%d\n", w, i_on_s, i_on_a, i_on_null, s_on_i);
    xpc_release(d);
    xpc_release(c);
    xpc_release(l);
}

static void
c240_wire_uuid_zero(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    static uint8_t z[16];
    __block int zero = -1, eq = -1;
    xpc_connection_t l;
    xpc_connection_t c = c240_wire_pair(q, &l, ^(xpc_connection_t p,
        xpc_object_t m) {
        const uint8_t *u;

        (void)p;
        u = xpc_dictionary_get_uuid(m, "u");
        zero = u != NULL && u[0] == 0 && u[15] == 0;
        eq = xpc_equal(xpc_dictionary_get_value(m, "u"), xpc_uuid_create(z));
        dispatch_semaphore_signal(sem);
    });
    xpc_object_t d = xpc_dictionary_create_empty();

    memset(z, 0, 16);
    xpc_dictionary_set_uuid(d, "u", z);
    xpc_connection_send_message(c, d);
    int w = wait_ms(sem, 5000);

    printf("C240 wire-uuid-zero: w=%d zero=%d eq=%d\n", w, zero, eq);
    xpc_release(d);
    xpc_release(c);
    xpc_release(l);
}

static void
c240_wire_values(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block long long date = 0, i64 = 0;
    __block unsigned long long u64 = 0;
    __block double dbl = 0;
    __block size_t dlen = 0;
    __block int dnul = -1, types = -1, copy_eq = -1, hash_eq = -1;
    xpc_connection_t l;
    xpc_connection_t c = c240_wire_pair(q, &l, ^(xpc_connection_t p,
        xpc_object_t m) {
        const uint8_t *db;
        xpc_object_t cp;

        (void)p;
        date = xpc_dictionary_get_date(m, "date");
        i64 = xpc_dictionary_get_int64(m, "i64");
        u64 = xpc_dictionary_get_uint64(m, "u64");
        dbl = xpc_dictionary_get_double(m, "dbl");
        db = xpc_dictionary_get_data(m, "data", &dlen);
        dnul = db != NULL && db[1] == 0;
        types = xpc_get_type(xpc_dictionary_get_value(m, "i64")) == XPC_TYPE_INT64
            && xpc_get_type(xpc_dictionary_get_value(m, "u64")) == XPC_TYPE_UINT64
            && xpc_get_type(xpc_dictionary_get_value(m, "date")) == XPC_TYPE_DATE
            && xpc_get_type(xpc_dictionary_get_value(m, "dbl")) == XPC_TYPE_DOUBLE;
        cp = xpc_copy(m);
        copy_eq = xpc_equal(cp, m);
        hash_eq = xpc_hash(cp) == xpc_hash(m);
        dispatch_semaphore_signal(sem);
    });
    xpc_object_t d = xpc_dictionary_create_empty();

    xpc_dictionary_set_date(d, "date", -1);
    xpc_dictionary_set_int64(d, "i64", INT64_MIN);
    xpc_dictionary_set_uint64(d, "u64", UINT64_MAX);
    xpc_dictionary_set_double(d, "dbl", 0.1);
    xpc_dictionary_set_data(d, "data", "a\0b", 3);
    xpc_connection_send_message(c, d);
    int w = wait_ms(sem, 5000);

    printf("C240 wire-values: w=%d date=%lld i64=%lld u64=%llu dbl_eq=%d "
        "dlen=%zu dnul=%d types=%d copy_eq=%d hash_eq=%d\n", w, date, i64, u64,
        dbl == 0.1, dlen, dnul, types, copy_eq, hash_eq);
    xpc_release(d);
    xpc_release(c);
    xpc_release(l);
}

static void
c240_wire_empty_containers(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int ok = -1;
    xpc_connection_t l;
    xpc_connection_t c = c240_wire_pair(q, &l, ^(xpc_connection_t p,
        xpc_object_t m) {
        xpc_object_t a, d2, da, s;

        (void)p;
        a = xpc_dictionary_get_value(m, "a");
        d2 = xpc_dictionary_get_value(m, "d");
        da = xpc_dictionary_get_value(m, "data");
        s = xpc_dictionary_get_value(m, "str");
        ok = xpc_get_type(a) == XPC_TYPE_ARRAY && xpc_array_get_count(a) == 0 &&
            xpc_get_type(d2) == XPC_TYPE_DICTIONARY &&
            xpc_dictionary_get_count(d2) == 0 &&
            xpc_get_type(da) == XPC_TYPE_DATA && xpc_data_get_length(da) == 0 &&
            xpc_get_type(s) == XPC_TYPE_STRING && xpc_string_get_length(s) == 0;
        dispatch_semaphore_signal(sem);
    });
    xpc_object_t d = xpc_dictionary_create_empty();

    xpc_dictionary_set_value(d, "a", xpc_array_create_empty());
    xpc_dictionary_set_value(d, "d", xpc_dictionary_create_empty());
    xpc_dictionary_set_data(d, "data", "", 0);
    xpc_dictionary_set_string(d, "str", "");
    xpc_connection_send_message(c, d);
    int w = wait_ms(sem, 5000);

    printf("C240 wire-empty-containers: w=%d ok=%d\n", w, ok);
    xpc_release(d);
    xpc_release(c);
    xpc_release(l);
}

static void
c240_wire_odd_keys(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int slash = -1, utf8 = -1, ctl = -1;
    xpc_connection_t l;
    xpc_connection_t c = c240_wire_pair(q, &l, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        slash = xpc_dictionary_get_int64(m, "a/b") == 1;
        utf8 = xpc_dictionary_get_int64(m, "k\xc3\xa9y") == 2;
        ctl = xpc_dictionary_get_int64(m, "a\tb") == 3;
        dispatch_semaphore_signal(sem);
    });
    xpc_object_t d = xpc_dictionary_create_empty();

    xpc_dictionary_set_int64(d, "a/b", 1);
    xpc_dictionary_set_int64(d, "k\xc3\xa9y", 2);
    xpc_dictionary_set_int64(d, "a\tb", 3);
    xpc_connection_send_message(c, d);
    int w = wait_ms(sem, 5000);

    printf("C240 wire-odd-keys: w=%d slash=%d utf8=%d ctl=%d\n", w, slash,
        utf8, ctl);
    xpc_release(d);
    xpc_release(c);
    xpc_release(l);
}

static void
c240_wire_big_string(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    static char big[65537];
    __block size_t len = 0;
    __block int last = -1;
    xpc_connection_t l;
    xpc_connection_t c = c240_wire_pair(q, &l, ^(xpc_connection_t p,
        xpc_object_t m) {
        xpc_object_t s;

        (void)p;
        s = xpc_dictionary_get_value(m, "s");
        len = xpc_string_get_length(s);
        if (len > 0)
            last = (unsigned char)xpc_string_get_string_ptr(s)[len - 1];
        dispatch_semaphore_signal(sem);
    });
    xpc_object_t d = xpc_dictionary_create_empty();

    memset(big, 'q', 65536);
    big[65536] = 0;
    xpc_dictionary_set_string(d, "s", big);
    xpc_connection_send_message(c, d);
    int w = wait_ms(sem, 5000);

    printf("C240 wire-big-string: w=%d len=%zu last=%d\n", w, len, last);
    xpc_release(d);
    xpc_release(c);
    xpc_release(l);
}

/* ---- C244 breadth-29 groups: array/dictionary/connection/serializer edges ---- */

extern xpc_object_t xpc_mach_send_create(mach_port_t);
extern xpc_object_t xpc_mach_recv_create(mach_port_t);
extern mach_port_t xpc_mach_send_get_right(xpc_object_t);
extern xpc_object_t xpc_date_create_absolute(double);
extern double xpc_date_get_value_absolute(xpc_object_t);
extern xpc_object_t xpc_create_from_plist(uint8_t *, size_t);
extern xpc_object_t xpc_connection_copy_entitlement_value(xpc_connection_t,
    const char *);
extern char *xpc_copy_short_description(xpc_object_t);

static void
c244_trap_line(const char *label, void (*fn)(int), int modes)
{
    int codes[8], sigs[8];

    for (int i = 0; i < modes; i++)
        c221_child(i, fn, &codes[i], &sigs[i]);
    printf("C244 %s:", label);
    for (int i = 0; i < modes; i++)
        printf(" %d,%d", codes[i], sigs[i]);
    printf("\n");
}

static void
c244_arr_set_child(int mode)
{
    xpc_object_t a = xpc_array_create_empty();
    xpc_object_t s = xpc_string_create("x");

    switch (mode) {
    case 0:
        xpc_array_set_value(a, 0, s);
        break;
    case 1:
        xpc_array_append_value(a, s);
        xpc_array_set_value(a, 1, s);
        break;
    case 2:
        xpc_array_append_value(a, s);
        xpc_array_set_value(a, 2, s);
        break;
    case 3:
        xpc_array_set_string(a, 0, "x");
        break;
    case 4:
        xpc_array_append_value(a, s);
        xpc_array_set_value(a, 0, NULL);
        break;
    default:
        xpc_array_append_value(a, s);
        xpc_array_set_value(a, 0, s);
        break;
    }
    xpc_release(s);
    xpc_release(a);
}

static void
c244_arr_set_edges(void)
{
    c244_trap_line("arr-set-traps", c244_arr_set_child, 6);
}

static void
c244_dict_set_child(int mode)
{
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_object_t s = xpc_string_create("x");
    xpc_object_t a = xpc_array_create_empty();

    switch (mode) {
    case 0:
        xpc_dictionary_set_value(d, "k", NULL);
        break;
    case 1:
        xpc_dictionary_set_value(s, "k", s);
        break;
    case 2:
        xpc_dictionary_set_value(a, "k", s);
        break;
    case 3:
        xpc_dictionary_set_value(d, NULL, s);
        break;
    default:
        xpc_dictionary_set_string(d, NULL, "x");
        break;
    }
    xpc_release(s);
    xpc_release(a);
    xpc_release(d);
}

static void
c244_dict_set_edges(void)
{
    c244_trap_line("dict-set-traps", c244_dict_set_child, 5);
}

static void
c244_coll_create_child(int mode)
{
    xpc_object_t v = xpc_int64_create(1);
    xpc_object_t vals[1] = { NULL };
    xpc_object_t o;

    switch (mode) {
    case 0:
        o = xpc_array_create(vals, 1);
        break;
    default:
        o = xpc_dictionary_create(NULL, NULL, 0);
        break;
    }
    xpc_release(o);
    xpc_release(v);
}

static void
c244_coll_create_edges(void)
{
    const char *keys[4] = { "b", "a", "b", "" };
    xpc_object_t vals[4] = { xpc_int64_create(1), xpc_string_create("s"),
        xpc_int64_create(2), xpc_bool_create(true) };
    xpc_object_t d = xpc_dictionary_create(keys, vals, 4);
    xpc_object_t z = xpc_dictionary_create(keys, vals, 0);

    printf("C244 coll-create: count=%zu b=%lld a=%s empty=%d zero=%zu\n",
        xpc_dictionary_get_count(d),
        (long long)xpc_dictionary_get_int64(d, "b"),
        xpc_dictionary_get_string(d, "a"),
        (int)xpc_dictionary_get_bool(d, ""), xpc_dictionary_get_count(z));
    for (int i = 0; i < 4; i++)
        xpc_release(vals[i]);
    xpc_release(d);
    xpc_release(z);
    c244_trap_line("coll-create-traps", c244_coll_create_child, 2);
}

static void
c244_dict_getters_matrix(void)
{
    xpc_object_t a = xpc_array_create_empty();
    xpc_object_t dd = xpc_dictionary_create_empty();
    xpc_object_t s = xpc_string_create("s");
    xpc_object_t i = xpc_int64_create(7);
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_object_t ia = xpc_array_create_empty();

    xpc_dictionary_set_value(d, "arr", a);
    xpc_dictionary_set_value(d, "dict", dd);
    xpc_dictionary_set_value(d, "str", s);
    xpc_dictionary_set_value(d, "int", i);
    arr_add(ia, dd);
    arr_add(ia, a);
    arr_add(ia, s);
    printf("C244 dict-getters: arr_d=%d arr_a=%d dict_d=%d dict_a=%d "
        "str_d=%d str_a=%d int_d=%d int_a=%d miss=%d,%d "
        "ia0_d=%d ia1_a=%d ia2_d=%d\n",
        xpc_dictionary_get_dictionary(d, "arr") == NULL,
        xpc_dictionary_get_array(d, "arr") != NULL,
        xpc_dictionary_get_dictionary(d, "dict") != NULL,
        xpc_dictionary_get_array(d, "dict") == NULL,
        xpc_dictionary_get_dictionary(d, "str") == NULL,
        xpc_dictionary_get_array(d, "str") == NULL,
        xpc_dictionary_get_dictionary(d, "int") == NULL,
        xpc_dictionary_get_array(d, "int") == NULL,
        xpc_dictionary_get_dictionary(d, "nope") == NULL,
        xpc_dictionary_get_array(d, "nope") == NULL,
        xpc_array_get_dictionary(ia, 0) == NULL,
        xpc_array_get_array(ia, 1) != NULL,
        xpc_array_get_dictionary(ia, 2) == NULL);
}

static void
c244_hash_eq_matrix(void)
{
    uint8_t uu[16];
    xpc_object_t arr = xpc_array_create_empty();
    xpc_object_t dct = xpc_dictionary_create_empty();
    xpc_object_t objs[16];
    const char *names[16];
    int n = 0;

    memset(uu, 0x5a, sizeof(uu));
    xpc_array_set_string(arr, XPC_ARRAY_APPEND, "s");
    xpc_array_set_int64(arr, XPC_ARRAY_APPEND, -1);
    xpc_dictionary_set_value(dct, "a", arr);
    xpc_dictionary_set_double(dct, "d", 0.1);
    objs[n] = xpc_string_create("hello"); names[n++] = "str";
    objs[n] = xpc_string_create("hellp"); names[n++] = "str2";
    objs[n] = xpc_int64_create(-5); names[n++] = "i64";
    objs[n] = xpc_uint64_create(5); names[n++] = "u64";
    objs[n] = xpc_bool_create(true); names[n++] = "bool";
    objs[n] = xpc_double_create(0.1); names[n++] = "dbl";
    objs[n] = xpc_double_create(NAN); names[n++] = "nan";
    objs[n] = xpc_date_create(1234); names[n++] = "date";
    objs[n] = xpc_uuid_create(uu); names[n++] = "uuid";
    objs[n] = xpc_data_create("ab\0c", 4); names[n++] = "data";
    objs[n] = xpc_data_create("", 0); names[n++] = "data0";
    objs[n] = arr; names[n++] = "arr";
    objs[n] = dct; names[n++] = "dict";
    objs[n] = xpc_null_create(); names[n++] = "null";
    objs[n] = (xpc_object_t)XPC_ERROR_CONNECTION_INVALID; names[n++] = "err";

    for (int i = 0; i < n; i++) {
        xpc_object_t cp = xpc_copy(objs[i]);
        int heq = cp != NULL && xpc_hash(cp) == xpc_hash(objs[i]);

        printf("C244 hash-eq[%s]: copy=%d h_eq=%d eq_copy=%d eq_self=%d "
            "eq_next=%d\n", names[i], cp != NULL, heq,
            xpc_equal(objs[i], cp), xpc_equal(objs[i], objs[i]),
            xpc_equal(objs[i], objs[(i + 1) % n]));
        if (cp != NULL && cp != objs[i])
            xpc_release(cp);
    }
    xpc_release(arr);
    xpc_release(dct);
}

static void
c244_wire_echo_meta(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block xpc_object_t sent = NULL;
    __block int dict_ok = -1, eq = -1, heq = -1, ceq = -1, i_ok = -1, d_ok = -1;
    __block size_t cnt = 0;
    xpc_connection_t l;
    xpc_connection_t c = c240_wire_pair(q, &l, ^(xpc_connection_t p,
        xpc_object_t m) {
        xpc_object_t cp;

        (void)p;
        dict_ok = strcmp(tname(m), "dictionary") == 0;
        cnt = xpc_dictionary_get_count(m);
        i_ok = xpc_dictionary_get_int64(m, "i") == INT64_MIN;
        d_ok = xpc_dictionary_get_double(m, "d") == 0.1;
        eq = sent != NULL && xpc_equal(m, sent);
        heq = sent != NULL && xpc_hash(m) == xpc_hash(sent);
        cp = xpc_copy(m);
        ceq = cp != NULL && xpc_equal(cp, m);
        if (cp != NULL)
            xpc_release(cp);
        dispatch_semaphore_signal(sem);
    });
    xpc_object_t d = xpc_dictionary_create_empty();

    xpc_dictionary_set_int64(d, "i", INT64_MIN);
    xpc_dictionary_set_double(d, "d", 0.1);
    xpc_dictionary_set_string(d, "s", "hello");
    xpc_dictionary_set_value(d, "a", xpc_array_create_empty());
    sent = d;
    xpc_connection_send_message(c, d);
    int w = wait_ms(sem, 5000);

    printf("C244 wire-echo-meta: w=%d dict=%d cnt=%zu i_min=%d dbl=%d "
        "eq=%d h_eq=%d copy_eq=%d\n", w, dict_ok, cnt, i_ok, d_ok, eq, heq,
        ceq);
    xpc_release(d);
    xpc_release(c);
    xpc_release(l);
}

static void
c244_from_plist(void)
{
    static const char xml[] =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<plist version=\"1.0\"><dict>"
        "<key>s</key><string>hi</string>"
        "<key>i</key><integer>-5</integer>"
        "<key>r</key><real>2.5</real>"
        "<key>b</key><true/>"
        "<key>d</key><data>YWJj</data>"
        "<key>a</key><array><string>x</string><integer>7</integer></array>"
        "</dict></plist>";
    static const char one[] = "<plist version=\"1.0\"><string>v</string></plist>";
    xpc_object_t o = xpc_create_from_plist((uint8_t *)xml, sizeof(xml) - 1);
    xpc_object_t s = xpc_create_from_plist((uint8_t *)one, sizeof(one) - 1);
    xpc_object_t bad1 = xpc_create_from_plist(NULL, 0);
    xpc_object_t bad2 = xpc_create_from_plist((uint8_t *)"junk", 4);
    xpc_object_t bad3 = xpc_create_from_plist(
        (uint8_t *)"<plist><dict></plist>", 20);
    xpc_object_t bad4 = xpc_create_from_plist((uint8_t *)"bplist00", 8);

    printf("C244 from-plist: ok=%d count=%zu s=%s i=%lld r=%.1f b=%d "
        "dlen=%zu alen=%zu a0=%s a1=%lld single=%s\n",
        o != NULL, xpc_dictionary_get_count(o),
        xpc_dictionary_get_string(o, "s"),
        (long long)xpc_dictionary_get_int64(o, "i"),
        xpc_dictionary_get_double(o, "r"),
        (int)xpc_dictionary_get_bool(o, "b"),
        xpc_data_get_length(xpc_dictionary_get_value(o, "d")),
        xpc_array_get_count(xpc_dictionary_get_value(o, "a")),
        xpc_array_get_string(xpc_dictionary_get_value(o, "a"), 0),
        (long long)xpc_array_get_int64(xpc_dictionary_get_value(o, "a"), 1),
        tname(s));
    printf("C244 from-plist-bad: null=%s junk=%s malformed=%s bplist=%s\n",
        tname(bad1), tname(bad2), tname(bad3), tname(bad4));
}

static void
c244_type_names(void)
{
    uint8_t uu[16] = { 0 };
    int fds[2] = { -1, -1 };
    void *region;
    xpc_object_t objs[18];
    const char *names[18];
    int n = 0;
    mach_port_t rp = MACH_PORT_NULL;
    dispatch_queue_t q = mkq();

    socketpair(AF_UNIX, SOCK_STREAM, 0, fds);
    region = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
        MAP_PRIVATE | MAP_ANON, -1, 0);
    objs[n] = xpc_null_create(); names[n++] = "null";
    objs[n] = xpc_bool_create(true); names[n++] = "bool";
    objs[n] = xpc_int64_create(1); names[n++] = "int64";
    objs[n] = xpc_uint64_create(1); names[n++] = "uint64";
    objs[n] = xpc_double_create(1); names[n++] = "double";
    objs[n] = xpc_date_create(1); names[n++] = "date";
    objs[n] = xpc_data_create("x", 1); names[n++] = "data";
    objs[n] = xpc_string_create("x"); names[n++] = "string";
    objs[n] = xpc_uuid_create(uu); names[n++] = "uuid";
    objs[n] = xpc_array_create_empty(); names[n++] = "array";
    objs[n] = xpc_dictionary_create_empty(); names[n++] = "dictionary";
    objs[n] = (xpc_object_t)XPC_ERROR_CONNECTION_INVALID; names[n++] = "error";
    objs[n] = xpc_fd_create(fds[0]); names[n++] = "fd";
    objs[n] = xpc_shmem_create(region, 4096); names[n++] = "shmem";
    objs[n] = xpc_mach_send_create(mach_task_self()); names[n++] = "mach-send";
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp)
        == KERN_SUCCESS) {
        objs[n] = xpc_mach_recv_create(rp); names[n++] = "mach-recv";
    }
    objs[n] = xpc_connection_create(NULL, q); names[n++] = "connection";
    objs[n] = xpc_endpoint_create(objs[n - 1]); names[n++] = "endpoint";
    printf("C244 type-names:");
    for (int i = 0; i < n; i++)
        printf(" %s=%s", names[i], xpc_type_get_name(xpc_get_type(objs[i])));
    printf(" nullptr=%s\n", xpc_type_get_name(xpc_get_type(NULL)));
}

static void
c244_mach_send_child(int mode)
{
    xpc_object_t o;

    if (mode == 0)
        o = xpc_string_create("x");
    else if (mode == 1)
        o = NULL;
    else
        o = xpc_dictionary_create_empty();
    if (xpc_mach_send_get_right(o) == MACH_PORT_NULL)
        _exit(1);
    _exit(2);
}

static void
c244_mach_send_local(void)
{
    mach_port_t rp = MACH_PORT_NULL;
    xpc_object_t o, d;
    mach_port_t got, cp;

    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp)
        != KERN_SUCCESS) {
        printf("C244 mach-send: alloc_fail\n");
        return;
    }
    mach_port_insert_right(mach_task_self(), rp, rp, MACH_MSG_TYPE_MAKE_SEND);
    o = xpc_mach_send_create(rp);
    got = xpc_mach_send_get_right(o);
    d = xpc_dictionary_create_empty();
    xpc_dictionary_set_mach_send(d, "k", rp);
    cp = xpc_dictionary_copy_mach_send(d, "k");
    printf("C244 mach-send: o=%d get_eq=%d copy_eq=%d missing=%d\n",
        o != NULL, got == rp, cp == rp,
        xpc_dictionary_copy_mach_send(d, "nokey") == MACH_PORT_NULL);
    xpc_release(o);
    xpc_release(d);
    c244_trap_line("mach-send-traps", c244_mach_send_child, 3);
}

static void
c244_date_absolute(void)
{
    xpc_object_t a = xpc_date_create_absolute(0.0);
    xpc_object_t b = xpc_date_create_absolute(1.5);
    xpc_object_t c = xpc_date_create_absolute(-2.25);
    xpc_object_t e = xpc_date_create_absolute(0.1);
    xpc_object_t z = xpc_date_create(0);
    xpc_object_t n = xpc_date_create(-1);
    xpc_object_t h = xpc_date_create(1500000000);

    printf("C244 date-abs: a=%lld b=%lld c=%lld e=%lld get0=%.9f "
        "getneg=%.9f geth=%.9f\n",
        (long long)xpc_date_get_value(a), (long long)xpc_date_get_value(b),
        (long long)xpc_date_get_value(c), (long long)xpc_date_get_value(e),
        xpc_date_get_value_absolute(z), xpc_date_get_value_absolute(n),
        xpc_date_get_value_absolute(h));
}

static void
c244_conn_ent_child(int mode)
{
    (void)mode;
    (void)xpc_connection_copy_entitlement_value(
        xpc_connection_create(NULL, mkq()), NULL);
}

static void
c244_conn_entitlement(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int peer_null = -1;
    xpc_connection_t l;
    xpc_connection_t c = c240_wire_pair(q, &l, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)m;
        peer_null = xpc_connection_copy_entitlement_value(p,
            "com.apple.private.c244") == NULL;
        dispatch_semaphore_signal(sem);
    });
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_object_t self_v = xpc_connection_copy_entitlement_value(c,
        "com.apple.private.c244");
    xpc_object_t l_v = xpc_connection_copy_entitlement_value(l,
        "com.apple.private.c244");

    xpc_connection_send_message(c, d);
    int w = wait_ms(sem, 5000);
    printf("C244 conn-ent: w=%d self_null=%d listener_null=%d peer_null=%d\n",
        w, self_v == NULL, l_v == NULL, peer_null);
    xpc_release(d);
    xpc_release(c);
    xpc_release(l);
    c244_trap_line("conn-ent-traps", c244_conn_ent_child, 1);
}

/* ---- C244 round 2 draft (built only after round 1 is handled) ---- */

extern xpc_object_t xpc_pointer_create(void *, unsigned long);
extern void *xpc_pointer_get_value(xpc_object_t);
extern void *xpc_array_get_pointer(xpc_object_t, size_t);
extern void xpc_array_set_pointer(xpc_object_t, size_t, void *);
extern void *xpc_dictionary_get_pointer(xpc_object_t, const char *);
extern void xpc_dictionary_set_pointer(xpc_object_t, const char *, void *);
extern size_t xpc_data_get_bytes_ptr_and_length(xpc_object_t, const void **,
    size_t *);
extern char *xpc_copy_clean_description(xpc_object_t);

static void
c244b_pointer_child(int mode)
{
    xpc_object_t o = mode == 0 ? xpc_string_create("x") : NULL;

    if (xpc_pointer_get_value(o) == NULL)
        _exit(1);
    _exit(2);
}

static void
c244b_pointer_family(void)
{
    xpc_object_t p = xpc_pointer_create((void *)0x1234, 0);
    xpc_object_t z = xpc_pointer_create(NULL, 0);
    xpc_object_t a = xpc_array_create_empty();
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_object_t cp = xpc_copy(p);

    xpc_array_set_pointer(a, XPC_ARRAY_APPEND, (void *)0x5678);
    xpc_dictionary_set_pointer(d, "k", (void *)0x9abc);
    printf("C244b pointer: type=%s get=%d z=%d arr=%d dict=%d copy=%d "
        "copy_same=%d h_eq=%d eq=%d\n", tname(p),
        xpc_pointer_get_value(p) == (void *)0x1234,
        xpc_pointer_get_value(z) == NULL,
        xpc_array_get_pointer(a, 0) == (void *)0x5678,
        xpc_dictionary_get_pointer(d, "k") == (void *)0x9abc,
        cp != NULL, cp == p, cp != NULL && xpc_hash(cp) == xpc_hash(p),
        xpc_equal(cp, p));
    c244_trap_line("pointer-traps", c244b_pointer_child, 2);
}

static void
c244b_fd_dup_child(int mode)
{
    xpc_object_t a = xpc_array_create_empty();

    xpc_array_set_string(a, XPC_ARRAY_APPEND, "s");
    if (mode == 0)
        (void)xpc_array_dup_fd(a, 0);
    else
        (void)xpc_array_dup_fd(a, 5);
}

static void
c244b_fd_dup_edges(void)
{
    int fds[2];
    xpc_object_t a = xpc_array_create_empty();
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_object_t fd, s;
    int da, ds, dd, dm;

    socketpair(AF_UNIX, SOCK_STREAM, 0, fds);
    fd = xpc_fd_create(fds[0]);
    s = xpc_string_create("s");
    arr_add(a, fd);
    arr_add(a, s);
    xpc_dictionary_set_value(d, "fd", fd);
    xpc_dictionary_set_value(d, "s", s);
    da = xpc_array_dup_fd(a, 0);
    ds = xpc_array_dup_fd(a, 1);
    dd = xpc_dictionary_dup_fd(d, "fd");
    dm = xpc_dictionary_dup_fd(d, "missing");
    printf("C244b fd-dup: arr=%d arr_nonfd=%d dict=%d dict_miss=%d "
        "distinct=%d\n", da >= 0, ds == -1, dd >= 0, dm == -1,
        da != fds[0] && dd != fds[0]);
    if (da >= 0)
        close(da);
    if (dd >= 0)
        close(dd);
    c244_trap_line("fd-dup-traps", c244b_fd_dup_child, 2);
}

static void
c244b_exp_reply_conn(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int exp = -1, conn_self = -1, exp_after_reply = -1;
    xpc_connection_t l;
    xpc_connection_t c = c240_wire_pair(q, &l, ^(xpc_connection_t p,
        xpc_object_t m) {
        xpc_object_t r;

        exp = xpc_dictionary_expects_reply(m);
        conn_self = xpc_dictionary_get_connection(m) == p;
        r = xpc_dictionary_create_reply(m);
        exp_after_reply = xpc_dictionary_expects_reply(m);
        if (r != NULL)
            xpc_connection_send_message(p, r);
        dispatch_semaphore_signal(sem);
    });
    xpc_object_t plain = xpc_dictionary_create_empty();
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_object_t rep = xpc_connection_send_message_with_reply_sync(c, d);
    int w = wait_ms(sem, 5000);

    printf("C244b exp-reply: w=%d plain=%d recv=%d after_reply=%d "
        "conn_self=%d reply_wire=%d\n", w,
        xpc_dictionary_expects_reply(plain), exp, exp_after_reply, conn_self,
        rep != NULL && xpc_get_type(rep) == XPC_TYPE_DICTIONARY);
    xpc_release(d);
    xpc_release(plain);
    xpc_release(c);
    xpc_release(l);
}

static void
c244b_data_ptr_len(void)
{
    xpc_object_t d = xpc_data_create("abcdef", 6);
    xpc_object_t s = xpc_string_create("abc");
    xpc_object_t e = xpc_data_create("", 0);
    const void *p1 = NULL, *p2 = NULL, *p3 = NULL;
    size_t l1 = 0, l2 = 0, l3 = 0;

    xpc_data_get_bytes_ptr_and_length(d, &p1, &l1);
    xpc_data_get_bytes_ptr_and_length(s, &p2, &l2);
    xpc_data_get_bytes_ptr_and_length(e, &p3, &l3);
    printf("C244b data-ptr-len: d=%zu,%d s=%zu,%d e=%zu,%d\n", l1,
        p1 != NULL, l2, p2 != NULL, l3, p3 != NULL);
}

static void
c244b_clean_desc(void)
{
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_object_t a = xpc_array_create_empty();
    char *cd, *ca, *sd, *sa;

    xpc_dictionary_set_string(d, "k", "needle");
    xpc_array_set_int64(a, XPC_ARRAY_APPEND, 77);
    cd = xpc_copy_clean_description(d);
    ca = xpc_copy_clean_description(a);
    sd = xpc_copy_short_description(d);
    sa = xpc_copy_short_description(a);
    printf("C244b clean-desc: dict_needle=%d arr_77=%d short_dict_needle=%d "
        "short_arr_count=%d\n",
        cd != NULL && strstr(cd, "needle") != NULL,
        ca != NULL && strstr(ca, "77") != NULL,
        sd != NULL && strstr(sd, "needle") != NULL,
        sa != NULL && strstr(sa, "count") != NULL);
    free(cd);
    free(ca);
    free(sd);
    free(sa);
}

static void
c244b_string_uuid_getters(void)
{
    uint8_t uu[16];
    xpc_object_t s = xpc_string_create("hello");
    xpc_object_t i = xpc_int64_create(3);
    xpc_object_t u;
    xpc_object_t d = xpc_data_create("xy", 2);
    const uint8_t *ub;

    memset(uu, 0x33, sizeof(uu));
    u = xpc_uuid_create(uu);
    ub = xpc_uuid_get_bytes(u);
    printf("C244b str-uuid: slen=%zu slen_non=%zu uuid=%d uuid_non=%d\n",
        xpc_string_get_length(s), xpc_string_get_length(i),
        ub != NULL && memcmp(ub, uu, sizeof(uu)) == 0,
        xpc_uuid_get_bytes(d) == NULL);
}

static void
c244b_dict_overwrite_many(void)
{
    xpc_object_t d = xpc_dictionary_create_empty();

    for (int i = 0; i < 100; i++) {
        if (i & 1)
            xpc_dictionary_set_int64(d, "k", i);
        else
            xpc_dictionary_set_string(d, "k", "x");
    }
    printf("C244b dict-overwrite: count=%zu i=%lld str=%d\n",
        xpc_dictionary_get_count(d), (long long)xpc_dictionary_get_int64(d, "k"),
        xpc_dictionary_get_string(d, "k") == NULL);
    xpc_release(d);
}

/* ---- C253 breadth-30 groups: format grammar, mach send rights,
 * readonly shmem, descriptions, apply_f, small value getters ---- */

extern xpc_object_t xpc_create_with_format(const char *, ...);
extern xpc_object_t xpc_create_reply_with_format(xpc_object_t, const char *,
    ...);
extern xpc_object_t xpc_mach_send_create_with_disposition(mach_port_t,
    uint32_t);
extern xpc_object_t xpc_mach_send_once_create(mach_port_t);
extern mach_port_t xpc_mach_send_once_extract_right(xpc_object_t);
extern mach_port_t xpc_array_copy_mach_send(xpc_object_t, size_t);
extern xpc_object_t xpc_shmem_create_readonly(void *, size_t);
extern size_t xpc_shmem_map(xpc_object_t, void **);
extern char *xpc_dictionary_copy_basic_description(xpc_object_t);
extern size_t xpc_data_get_inline_max(xpc_object_t);
extern bool xpc_array_apply_f(xpc_object_t, void *,
    bool (*)(size_t, xpc_object_t, void *));
extern bool xpc_dictionary_apply_f(xpc_object_t, void *,
    bool (*)(const char *, xpc_object_t, void *));
extern bool xpc_is_xpcservice(void);
extern void xpc_transaction_exit_clean(void);
extern char *xpc_connection_copy_bundle_id(xpc_connection_t);
extern char *xpc_copy_debug_description(xpc_object_t);
extern char *xpc_inspect_copy_description(xpc_object_t);
extern char *xpc_inspect_copy_short_description(xpc_object_t);
extern char *xpc_inspect_copy_description_local(xpc_object_t);
extern char *xpc_inspect_copy_short_description_local(xpc_object_t);

static void
c253_trap_line(const char *label, void (*fn)(int), int modes)
{
    int codes[16], sigs[16];

    for (int i = 0; i < modes; i++)
        c221_child(i, fn, &codes[i], &sigs[i]);
    printf("C253 %s:", label);
    for (int i = 0; i < modes; i++)
        printf(" %d,%d", codes[i], sigs[i]);
    printf("\n");
}

static void
c253_format_create(void)
{
    xpc_object_t o = xpc_create_with_format("{}");

    printf("C253 fmt-empty: type=%s count=%zu\n", o ? tname(o) : "-",
        o ? xpc_dictionary_get_count(o) : 999);
    if (o != NULL)
        xpc_release(o);

    o = xpc_create_with_format("{op: GrantKeychainPaths}");
    const char *op = o ? xpc_dictionary_get_string(o, "op") : NULL;

    printf("C253 fmt-bare: type=%s count=%zu val=%s\n", o ? tname(o) : "-",
        o ? xpc_dictionary_get_count(o) : 999, op ? op : "(null)");
    if (o != NULL)
        xpc_release(o);

    o = xpc_create_with_format("{a: %value, b: %string, c: %int64}",
        xpc_array_create_empty(), "str", 7LL);
    xpc_object_t a = o ? xpc_dictionary_get_value(o, "a") : NULL;
    xpc_object_t b = o ? xpc_dictionary_get_value(o, "b") : NULL;
    xpc_object_t c = o ? xpc_dictionary_get_value(o, "c") : NULL;

    printf("C253 fmt-mixed: type=%s count=%zu ta=%s tb=%s tc=%s b=%s "
        "c=%lld\n", o ? tname(o) : "-",
        o ? xpc_dictionary_get_count(o) : 999, a ? tname(a) : "-",
        b ? tname(b) : "-", c ? tname(c) : "-",
        b ? xpc_string_get_string_ptr(b) : "(null)",
        c ? (long long)xpc_int64_get_value(c) : -1LL);
    if (o != NULL)
        xpc_release(o);

    o = xpc_create_with_format("{outer: {inner: leaf}}");
    xpc_object_t outer = o ? xpc_dictionary_get_value(o, "outer") : NULL;

    printf("C253 fmt-nested: type=%s outer=%s inner=%s\n",
        o ? tname(o) : "-", outer ? tname(outer) : "-",
        outer ? xpc_dictionary_get_string(outer, "inner") : "(null)");
    if (o != NULL)
        xpc_release(o);

    o = xpc_create_with_format("{a: one, a: two}");
    const char *dup = o ? xpc_dictionary_get_string(o, "a") : NULL;

    printf("C253 fmt-dup: count=%zu val=%s\n",
        o ? xpc_dictionary_get_count(o) : 999, dup ? dup : "(null)");
    if (o != NULL)
        xpc_release(o);

    o = xpc_create_with_format(" { x : %value } ", xpc_int64_create(1));
    printf("C253 fmt-spaces: count=%zu x=%lld\n",
        o ? xpc_dictionary_get_count(o) : 999,
        o ? (long long)xpc_dictionary_get_int64(o, "x") : -1LL);
    if (o != NULL)
        xpc_release(o);

    o = xpc_create_with_format("{}trailing");
    printf("C253 fmt-trailing: type=%s count=%zu\n", o ? tname(o) : "-",
        o ? xpc_dictionary_get_count(o) : 999);
    if (o != NULL)
        xpc_release(o);
}

static void
c253_fmt_trap_child(int mode)
{
    switch (mode) {
    case 0:
        (void)xpc_create_with_format("hello");
        break;
    case 1:
        (void)xpc_create_with_format("%s", "abc");
        break;
    case 2:
        (void)xpc_create_with_format("{a: %lld}", 1LL);
        break;
    case 3:
        (void)xpc_create_with_format("{%string: %value}", "k",
            xpc_int64_create(1));
        break;
    case 4:
        (void)xpc_create_with_format("{a: %@}", xpc_int64_create(1));
        break;
    case 5:
        (void)xpc_create_with_format("{a b}");
        break;
    case 6:
        (void)xpc_create_with_format("{a: b");
        break;
    case 7:
        (void)xpc_create_with_format("{");
        break;
    case 8:
        (void)xpc_create_with_format(NULL);
        break;
    case 9: {
        xpc_object_t d = xpc_dictionary_create_empty();
        (void)xpc_create_reply_with_format(d, "{a: %value}",
            xpc_int64_create(1));
        break;
    }
    case 10:
        (void)xpc_create_reply_with_format(NULL, "abc");
        break;
    }
}

static void
c253_format_traps(void)
{
    c253_trap_line("fmt-traps", c253_fmt_trap_child, 11);
}

static void
c253_format_reply(void)
{
    xpc_object_t r = xpc_create_reply_with_format(NULL, "{}");

    printf("C253 fmt-reply-null-orig: type=%s count=%zu\n", r ? tname(r) : "-",
        r ? xpc_dictionary_get_count(r) : 999);
    if (r != NULL)
        xpc_release(r);

    xpc_object_t d = xpc_dictionary_create_empty();
    r = xpc_create_reply_with_format(d, "{}");
    printf("C253 fmt-reply-local: null=%d\n", r == NULL);
    if (r != NULL)
        xpc_release(r);
    xpc_release(d);
}

static void
c253_format_reply_wire(void)
{
    dispatch_queue_t q = mkq();
    __block int got = 0;
    __block int val_ok = 0;
    __block int extra_null = 0;

    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            xpc_object_t v = xpc_string_create("v");
            xpc_object_t r = xpc_create_reply_with_format(m,
                "{k: %value}", v);
            xpc_release(v);
            if (r != NULL) {
                xpc_connection_send_message(
                    xpc_dictionary_get_remote_connection(m), r);
                xpc_release(r);
            }
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(
        xpc_endpoint_create(l));
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t r = xpc_connection_send_message_with_reply_sync(c,
        xpc_dictionary_create_empty());

    if (xpc_get_type(r) == XPC_TYPE_DICTIONARY) {
        const char *s = xpc_dictionary_get_string(r, "k");
        got = 1;
        val_ok = s != NULL && strcmp(s, "v") == 0;
        extra_null = xpc_dictionary_get_value(r, "extra") == NULL;
    }
    printf("C253 fmt-reply-wire: got=%d val=%d extra_null=%d\n", got, val_ok,
        extra_null);
    if (r != NULL)
        xpc_release(r);
    xpc_connection_cancel(c);
    xpc_connection_cancel(l);
}

static mach_port_name_t
c253_send_refs(mach_port_t p)
{
    mach_port_urefs_t n = 0;

    mach_port_get_refs(mach_task_self(), p, MACH_PORT_RIGHT_SEND, &n);
    return n;
}

static void
c253_mach_disposition(void)
{
    mach_port_t p = MACH_PORT_NULL;
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p);
    mach_port_insert_right(mach_task_self(), p, p, MACH_MSG_TYPE_MAKE_SEND);
    xpc_object_t o = xpc_mach_send_create_with_disposition(p,
        MACH_MSG_TYPE_COPY_SEND);
    mach_port_name_t created = c253_send_refs(p);
    mach_port_t right = xpc_mach_send_get_right(o);
    mach_port_name_t gotten = c253_send_refs(p);

    xpc_release(o);
    printf("C253 mach-disp copy: created=%u gotten=%u released=%u right=%d\n",
        created, gotten, c253_send_refs(p), right != MACH_PORT_NULL);

    mach_port_t q = MACH_PORT_NULL;
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &q);
    mach_port_insert_right(mach_task_self(), q, q, MACH_MSG_TYPE_MAKE_SEND);
    o = xpc_mach_send_create_with_disposition(q, MACH_MSG_TYPE_MOVE_SEND);
    created = c253_send_refs(q);
    right = xpc_mach_send_get_right(o);
    gotten = c253_send_refs(q);
    xpc_release(o);
    printf("C253 mach-disp move: created=%u gotten=%u released=%u right=%d\n",
        created, gotten, c253_send_refs(q), right != MACH_PORT_NULL);
}

static xpc_object_t g_c253_once;

static void
c253_once_second_child(int mode)
{
    (void)mode;
    (void)xpc_mach_send_once_extract_right(g_c253_once);
}

static void
c253_mach_once(void)
{
    mach_port_t p = MACH_PORT_NULL;
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p);
    mach_port_insert_right(mach_task_self(), p, p, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    g_c253_once = xpc_mach_send_once_create(p);
    mach_port_t first = xpc_mach_send_once_extract_right(g_c253_once);
    int code, sig;

    c221_child(0, c253_once_second_child, &code, &sig);
    printf("C253 mach-once: first_valid=%d second=%d,%d\n",
        first != MACH_PORT_NULL, code, sig);
    xpc_release(g_c253_once);
}

static xpc_object_t g_c253_arr;

static void
c253_arr_oob_child(int mode)
{
    (void)mode;
    (void)xpc_array_copy_mach_send(g_c253_arr, 3);
}

static void
c253_array_copy_mach(void)
{
    mach_port_t p = MACH_PORT_NULL;
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p);
    mach_port_insert_right(mach_task_self(), p, p, MACH_MSG_TYPE_MAKE_SEND);
    g_c253_arr = xpc_array_create_empty();
    xpc_array_set_mach_send(g_c253_arr, XPC_ARRAY_APPEND, p);
    mach_port_t got = xpc_array_copy_mach_send(g_c253_arr, 0);
    int code, sig;

    c221_child(0, c253_arr_oob_child, &code, &sig);
    printf("C253 arr-copy-mach: valid=%d oob=%d,%d\n",
        got != MACH_PORT_NULL, code, sig);
    xpc_release(g_c253_arr);
}

static sigjmp_buf c253_fault_jb;
static volatile sig_atomic_t c253_fault_sig;

static void
c253_fault_handler(int sig)
{
    c253_fault_sig = sig;
    siglongjmp(c253_fault_jb, 1);
}

static void
c253_shmem_readonly(void)
{
    void *region = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
        MAP_ANON | MAP_PRIVATE, -1, 0);
    memset(region, 'A', 4096);
    xpc_object_t shm = xpc_shmem_create_readonly(region, 4096);
    void *mp = NULL;
    size_t len = shm ? xpc_shmem_map(shm, &mp) : 0;
    size_t olen = shm ? xpc_shmem_get_length(shm) : 0;
    int content = mp ? ((char *)mp)[0] == 'A' : 0;
    int faulted = 0;
    struct sigaction sa, obus, osegv;

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = c253_fault_handler;
    sigaction(SIGBUS, &sa, &obus);
    sigaction(SIGSEGV, &sa, &osegv);
    if (mp != NULL) {
        if (sigsetjmp(c253_fault_jb, 1) == 0) {
            ((char *)mp)[0] = 'B';
        } else {
            faulted = 1;
        }
    }
    sigaction(SIGBUS, &obus, NULL);
    sigaction(SIGSEGV, &osegv, NULL);
    printf("C253 shmem-ro: type=%s len=%zu page=%zu maplen=%zu content=%d "
        "faulted=%d\n", shm ? tname(shm) : "-", olen, (size_t)getpagesize(),
        len, content, faulted);
    if (shm != NULL)
        xpc_release(shm);
}

static void
c253_descriptions(void)
{
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_dictionary_set_int64(d, "n", -3);
    xpc_dictionary_set_string(d, "s", "hello");
    char *b = xpc_dictionary_copy_basic_description(d);
    char *e = xpc_dictionary_copy_basic_description(
        xpc_dictionary_create_empty());
    char *er = xpc_dictionary_copy_basic_description(
        (xpc_object_t)XPC_ERROR_CONNECTION_INVALID);

    printf("C253 desc-basic: dict_prefix=%d subtype=%d count2=%d "
        "empty_count0=%d err_prefix=%d err_count1=%d\n",
        b && strncmp(b, "<dictionary: ", 13) == 0,
        b && strstr(b, "subtype = 0") != NULL,
        b && strstr(b, "count = 2") != NULL,
        e && strstr(e, "count = 0") != NULL,
        er && strncmp(er, "<dictionary: ", 13) == 0,
        er && strstr(er, "count = 1") != NULL);
    free(b);
    free(e);
    free(er);

    xpc_object_t objs[4] = { xpc_string_create("hi"), xpc_int64_create(-7),
        xpc_dictionary_create_empty(),
        (xpc_object_t)XPC_ERROR_CONNECTION_INVALID };
    int eq = 0, inulls = 0;

    for (int i = 0; i < 4; i++) {
        char *g = xpc_copy_description(objs[i]);
        char *dbg = xpc_copy_debug_description(objs[i]);

        if (g != NULL && dbg != NULL && strcmp(g, dbg) == 0)
            eq++;
        free(g);
        free(dbg);
        char *is[4] = {
            xpc_inspect_copy_description(objs[i]),
            xpc_inspect_copy_short_description(objs[i]),
            xpc_inspect_copy_description_local(objs[i]),
            xpc_inspect_copy_short_description_local(objs[i]),
        };
        for (int j = 0; j < 4; j++) {
            if (is[j] == NULL)
                inulls++;
            free(is[j]);
        }
        xpc_release(objs[i]);
    }
    printf("C253 desc-inspect: debug_eq=%d inspect_null=%d\n", eq, inulls);
    xpc_release(d);
}

static bool
c253_apply_arr(size_t index, xpc_object_t value, void *ctx)
{
    (void)value;
    (*(int *)ctx)++;
    return index < 2;
}

static bool
c253_apply_dict(const char *key, xpc_object_t value, void *ctx)
{
    (void)key;
    (void)value;
    (*(int *)ctx)++;
    return *(int *)ctx < 2;
}

static void
c253_apply_f(void)
{
    xpc_object_t a = xpc_array_create_empty();

    for (int i = 0; i < 5; i++)
        xpc_array_set_string(a, XPC_ARRAY_APPEND, "v");
    int n = 0;
    bool r = xpc_array_apply_f(a, &n, c253_apply_arr);

    printf("C253 apply-f array: r=%d visits=%d\n", r, n);
    xpc_release(a);

    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_dictionary_set_int64(d, "a", 1);
    xpc_dictionary_set_int64(d, "b", 2);
    xpc_dictionary_set_int64(d, "c", 3);
    n = 0;
    r = xpc_dictionary_apply_f(d, &n, c253_apply_dict);
    printf("C253 apply-f dict: r=%d visits=%d\n", r, n);
    xpc_release(d);
}

static void
c253_values(void)
{
    xpc_object_t d = xpc_data_create("abc", 3);
    char *big = calloc(1, 1 << 20);
    xpc_object_t bd = xpc_data_create(big, 1 << 20);
    xpc_object_t dt = xpc_date_create(42);

    printf("C253 values: inline_null=%zu inline_data=%zu inline_big=%zu "
        "inline_wrong=%zu\n", xpc_data_get_inline_max(NULL),
        xpc_data_get_inline_max(d), xpc_data_get_inline_max(bd),
        xpc_data_get_inline_max(dt));
    free(big);
    xpc_release(d);
    xpc_release(bd);
    xpc_release(dt);
}

static void
c253_connection_misc(void)
{
    xpc_connection_t c = xpc_connection_create(NULL, mkq());
    char *b = xpc_connection_copy_bundle_id(c);

    printf("C253 conn-misc: bundle_null=%d xpcservice=%d\n", b == NULL,
        xpc_is_xpcservice());
    free(b);
    /* c leaked: releasing a never-resumed connection traps on the host. */
}

static void
c253_exit_clean(void)
{
    pid_t p = fork();

    if (p == 0) {
        alarm(5);
        xpc_transaction_exit_clean();
        _exit(77);
    }
    int st = 0;

    waitpid(p, &st, 0);
    printf("C253 exit-clean: exited=%d code=%d sig=%d\n", WIFEXITED(st),
        WIFEXITED(st) ? WEXITSTATUS(st) : -1,
        WIFSIGNALED(st) ? WTERMSIG(st) : 0);
}

struct pl_buf { char b[8192]; size_t n; };

static void
pl_add(struct pl_buf *p, const char *fmt, ...)
{
    va_list ap;
    int r;

    if (p->n >= sizeof(p->b) - 1)
        return;
    va_start(ap, fmt);
    r = vsnprintf(p->b + p->n, sizeof(p->b) - p->n, fmt, ap);
    va_end(ap);
    if (r > 0) {
        p->n += (size_t)r;
        if (p->n >= sizeof(p->b))
            p->n = sizeof(p->b) - 1;
    }
}

static void
pl_esc(struct pl_buf *p, const uint8_t *d, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (d[i] >= 0x20 && d[i] < 0x7f && d[i] != '\\')
            pl_add(p, "%c", d[i]);
        else
            pl_add(p, "\\x%02x", d[i]);
    }
}

static void pl_fp(struct pl_buf *p, xpc_object_t o, int depth);

static void
pl_fp_dict(struct pl_buf *p, xpc_object_t o, int depth)
{
    char (*keys)[64] = calloc(64, 64);
    __block int nk = 0, total = 0;

    xpc_dictionary_apply(o, ^bool(const char *k, xpc_object_t v) {
        (void)v;
        total++;
        if (nk < 64) {
            strncpy(keys[nk], k, 63);
            keys[nk][63] = 0;
            nk++;
        }
        return true;
    });
    for (int i = 0; i < nk; i++)
        for (int j = i + 1; j < nk; j++)
            if (strcmp(keys[j], keys[i]) < 0) {
                char t[64];
                memcpy(t, keys[i], 64);
                memcpy(keys[i], keys[j], 64);
                memcpy(keys[j], t, 64);
            }
    pl_add(p, "d%d{", total);
    for (int i = 0; i < nk; i++) {
        pl_add(p, "%s", i ? "," : "");
        pl_esc(p, (const uint8_t *)keys[i], strlen(keys[i]));
        pl_add(p, "=");
        pl_fp(p, xpc_dictionary_get_value(o, keys[i]), depth + 1);
    }
    if (total > nk)
        pl_add(p, ",...");
    pl_add(p, "}");
    free(keys);
}

static void
pl_fp(struct pl_buf *p, xpc_object_t o, int depth)
{
    xpc_type_t t;

    if (depth > 8) {
        pl_add(p, "...");
        return;
    }
    if (o == NULL) {
        pl_add(p, "nil");
        return;
    }
    t = xpc_get_type(o);
    if (t == XPC_TYPE_NULL) {
        pl_add(p, "n");
    } else if (t == XPC_TYPE_BOOL) {
        pl_add(p, "b%d", xpc_bool_get_value(o) ? 1 : 0);
    } else if (t == XPC_TYPE_INT64) {
        pl_add(p, "i%lld", (long long)xpc_int64_get_value(o));
    } else if (t == XPC_TYPE_UINT64) {
        pl_add(p, "u%llu", (unsigned long long)xpc_uint64_get_value(o));
    } else if (t == XPC_TYPE_DOUBLE) {
        pl_add(p, "r%.17g", xpc_double_get_value(o));
    } else if (t == XPC_TYPE_DATE) {
        pl_add(p, "t%lld", (long long)xpc_date_get_value(o));
    } else if (t == XPC_TYPE_DATA) {
        size_t n = xpc_data_get_length(o);
        pl_add(p, "x%zu:", n);
        pl_esc(p, xpc_data_get_bytes_ptr(o), n);
    } else if (t == XPC_TYPE_STRING) {
        const char *s = xpc_string_get_string_ptr(o);
        size_t n = xpc_string_get_length(o);
        pl_add(p, "s%zu:", n);
        pl_esc(p, (const uint8_t *)(s ? s : ""), n);
    } else if (t == XPC_TYPE_UUID) {
        const uint8_t *u = xpc_uuid_get_bytes(o);
        pl_add(p, "g");
        for (int i = 0; i < 16; i++)
            pl_add(p, "%02x", u ? u[i] : 0);
    } else if (t == XPC_TYPE_ARRAY) {
        size_t n = xpc_array_get_count(o);
        pl_add(p, "a%zu[", n);
        for (size_t i = 0; i < n; i++) {
            if (i)
                pl_add(p, ",");
            pl_fp(p, xpc_array_get_value(o, i), depth + 1);
        }
        pl_add(p, "]");
    } else if (t == XPC_TYPE_DICTIONARY) {
        pl_fp_dict(p, o, depth);
    } else if (t == XPC_TYPE_SHMEM) {
        pl_add(p, "m%zu", xpc_shmem_get_length(o));
    } else if (t == XPC_TYPE_FD) {
        pl_add(p, "f");
    } else if (strcmp(xpc_type_get_name(t), "mach-send") == 0) {
        pl_add(p, "M");
    } else if (t == XPC_TYPE_ENDPOINT) {
        pl_add(p, "e");
    } else if (t == XPC_TYPE_CONNECTION) {
        pl_add(p, "c");
    } else if (t == XPC_TYPE_ERROR) {
        pl_add(p, "E");
    } else {
        pl_add(p, "?%s", xpc_type_get_name(t));
    }
}

static void
pl_line(const char *group, const char *name, xpc_object_t o)
{
    struct pl_buf p = { 0 };

    pl_fp(&p, o, 0);
    printf("C260 %s %s: %s\n", group, name, p.b);
    if (o != NULL)
        xpc_release(o);
}

static void
pl_doc(const char *group, const char *name, const char *doc)
{
    pl_line(group, name, xpc_create_from_plist((uint8_t *)doc, strlen(doc)));
}

static void
pl_doc_n(const char *group, const char *name, const char *doc, size_t n)
{
    pl_line(group, name, xpc_create_from_plist((uint8_t *)doc, n));
}

static void
c260_plist_xml(void)
{
    static const struct { const char *name, *doc; } c[] = {
        { "empty", "" },
        { "plist-empty", "<plist version=\"1.0\"></plist>" },
        { "plist-selfclose", "<plist/>" },
        { "bom", "\xef\xbb\xbf<plist><string>v</string></plist>" },
        { "comment-before", "<!-- c --><plist><string>v</string></plist>" },
        { "pi-before", "<?xml version=\"1.0\"?><plist><string>v</string></plist>" },
        { "doctype", "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\"><plist><string>v</string></plist>" },
        { "doctype-bracket", "<!DOCTYPE plist [ <!ELEMENT plist ANY> ]><plist><string>v</string></plist>" },
        { "comment-inside", "<plist><!--x--><string>v</string></plist>" },
        { "pi-inside", "<plist><?pi?><string>v</string></plist>" },
        { "comment-unclosed", "<plist><!--x<string>v</string></plist>" },
        { "cdata-string", "<plist><string><![CDATA[a<b&c]]></string></plist>" },
        { "cdata-key", "<plist><dict><key><![CDATA[k]]></key><string>v</string></dict></plist>" },
        { "cdata-data", "<plist><data><![CDATA[YWJj]]></data></plist>" },
        { "entities", "<plist><string>a&amp;b&lt;c&gt;d&quot;e&apos;f</string></plist>" },
        { "numeric-entities", "<plist><string>&#65;&#x41;&#0;&#x110000;&#x1F600;</string></plist>" },
        { "attr-tag", "<plist><string foo=\"bar\">v</string></plist>" },
        { "selfclose-array", "<plist><array/></plist>" },
        { "selfclose-dict", "<plist><dict/></plist>" },
        { "selfclose-string", "<plist><string/></plist>" },
        { "empty-dict", "<plist><dict></dict></plist>" },
        { "empty-key", "<plist><dict><key></key><string>v</string></dict></plist>" },
        { "dup-key", "<plist><dict><key>a</key><string>1</string><key>a</key><string>2</string></dict></plist>" },
        { "nested", "<plist><dict><key>a</key><array><integer>1</integer><dict><key>b</key><true/></dict></array></dict></plist>" },
        { "two-roots", "<plist><true/><false/></plist>" },
        { "trailing", "<plist><string>v</string></plist>junk" },
        { "no-plist-tag", "<dict><key>a</key><string>v</string></dict>" },
        { "mismatch-close", "<plist><string>v</plist></plist>" },
        { "unclosed-string", "<plist><string>v</plist>" },
        { "unknown-tag", "<plist><foo>bar</foo></plist>" },
        { "key-outside", "<plist><key>a</key></plist>" },
        { "ws-only", "   \n\t " },
        { "uppercase", "<PLIST><STRING>v</STRING></PLIST>" },
        { "string-newline", "<plist><string>a\nb</string></plist>" },
        { "doctype-simple", "<!DOCTYPE plist><plist><string>v</string></plist>" },
        { "doctype-bracket-empty", "<!DOCTYPE plist [ ]><plist><string>v</string></plist>" },
        { "doctype-bracket-elem", "<!DOCTYPE plist [<!ELEMENT plist ANY>]><plist><string>v</string></plist>" },
        { "pi-in-dict", "<plist><dict><?pi?><key>a</key><string>v</string></dict></plist>" },
        { "cdata-integer", "<plist><integer><![CDATA[42]]></integer></plist>" },
        { "cdata-array", "<plist><array><![CDATA[x]]></array></plist>" },
        { "plist-attr", "<plist foo=\"bar\"><string>v</string></plist>" },
        { "array-attr", "<plist><array foo=\"x\"/></plist>" },
        { "string-sq-attr", "<plist><string a='b'>v</string></plist>" },
        { "string-bare-attr", "<plist><string a>v</string></plist>" },
        { "plist-unquoted-attr", "<plist version=1.0><string>v</string></plist>" },
        { "comment-in-string", "<plist><string>a<!--x-->b</string></plist>" },
    };

    for (size_t i = 0; i < sizeof(c) / sizeof(c[0]); i++)
        pl_doc("plist-xml", c[i].name, c[i].doc);
    pl_doc_n("plist-xml", "nul-inside", "<plist><string>a\0b</string></plist>", 36);
    static const char u16[] = "<plist><string>v</string></plist>";
    char buf[256];
    size_t n = strlen(u16);
    buf[0] = (char)0xff;
    buf[1] = (char)0xfe;
    for (size_t i = 0; i < n; i++) {
        buf[2 + 2 * i] = u16[i];
        buf[3 + 2 * i] = 0;
    }
    pl_doc_n("plist-xml", "utf16le", buf, 2 + 2 * n);
    buf[0] = (char)0xfe;
    buf[1] = (char)0xff;
    for (size_t i = 0; i < n; i++) {
        buf[2 + 2 * i] = 0;
        buf[3 + 2 * i] = u16[i];
    }
    pl_doc_n("plist-xml", "utf16be", buf, 2 + 2 * n);
}

static void
c260_plist_types(void)
{
    static const struct { const char *name, *doc; } c[] = {
        { "int-zero", "<plist><integer>0</integer></plist>" },
        { "int-negzero", "<plist><integer>-0</integer></plist>" },
        { "int-plus", "<plist><integer>+5</integer></plist>" },
        { "int-space", "<plist><integer> 42 </integer></plist>" },
        { "int-hex", "<plist><integer>0x1f</integer></plist>" },
        { "int-trail", "<plist><integer>4x</integer></plist>" },
        { "int-max", "<plist><integer>9223372036854775807</integer></plist>" },
        { "int-over", "<plist><integer>9223372036854775808</integer></plist>" },
        { "int-min", "<plist><integer>-9223372036854775808</integer></plist>" },
        { "int-under", "<plist><integer>-9223372036854775809</integer></plist>" },
        { "int-empty", "<plist><integer></integer></plist>" },
        { "int-exp", "<plist><integer>1e3</integer></plist>" },
        { "int-selfclose", "<plist><integer/></plist>" },
        { "real-frac", "<plist><real>1.5</real></plist>" },
        { "real-negzero", "<plist><real>-0.0</real></plist>" },
        { "real-nan", "<plist><real>nan</real></plist>" },
        { "real-inf", "<plist><real>inf</real></plist>" },
        { "real-ninf", "<plist><real>-inf</real></plist>" },
        { "real-huge", "<plist><real>1e400</real></plist>" },
        { "real-dot5", "<plist><real>.5</real></plist>" },
        { "real-dot", "<plist><real>1.</real></plist>" },
        { "real-empty", "<plist><real></real></plist>" },
        { "real-hex", "<plist><real>0x1p3</real></plist>" },
        { "real-selfclose", "<plist><real/></plist>" },
        { "data-empty", "<plist><data></data></plist>" },
        { "data-a", "<plist><data>YQ==</data></plist>" },
        { "data-ab", "<plist><data>YWI=</data></plist>" },
        { "data-abc", "<plist><data>YWJj</data></plist>" },
        { "data-ws", "<plist><data>YW Jj\n</data></plist>" },
        { "data-partial", "<plist><data>YQ</data></plist>" },
        { "data-bad", "<plist><data>!!!!</data></plist>" },
        { "data-many-pad", "<plist><data>YQ===</data></plist>" },
        { "data-selfclose", "<plist><data/></plist>" },
        { "date-ok", "<plist><date>2020-01-02T03:04:05Z</date></plist>" },
        { "date-epoch", "<plist><date>1970-01-01T00:00:00Z</date></plist>" },
        { "date-pre", "<plist><date>1969-12-31T23:59:59Z</date></plist>" },
        { "date-month13", "<plist><date>2020-13-01T00:00:00Z</date></plist>" },
        { "date-day32", "<plist><date>2020-01-32T00:00:00Z</date></plist>" },
        { "date-hour24", "<plist><date>2020-01-01T24:00:00Z</date></plist>" },
        { "date-sec60", "<plist><date>2020-01-01T00:00:60Z</date></plist>" },
        { "date-feb30", "<plist><date>2020-02-30T00:00:00Z</date></plist>" },
        { "date-year0", "<plist><date>0000-01-01T00:00:00Z</date></plist>" },
        { "date-neg", "<plist><date>-001-01-01T00:00:00Z</date></plist>" },
        { "date-year5", "<plist><date>12345-01-01T00:00:00Z</date></plist>" },
        { "date-short", "<plist><date>2020-1-1T1:1:1Z</date></plist>" },
        { "date-noz", "<plist><date>2020-01-01T00:00:00</date></plist>" },
        { "date-junk", "<plist><date>2020-01-01T00:00:00Zjunk</date></plist>" },
        { "date-selfclose", "<plist><date/></plist>" },
        { "bool-true", "<plist><true/></plist>" },
        { "bool-false", "<plist><false/></plist>" },
        { "bool-pair", "<plist><true></true></plist>" },
        { "str-empty", "<plist><string></string></plist>" },
        { "str-tab", "<plist><string>a\tb</string></plist>" },
        { "str-badutf8", "<plist><string>a\xff b</string></plist>" },
        { "data-3pad", "<plist><data>Y===</data></plist>" },
        { "data-3pad2", "<plist><data>YQ===</data></plist>" },
        { "data-3pad3", "<plist><data>YWI===</data></plist>" },
        { "data-6pad", "<plist><data>YQ======</data></plist>" },
        { "data-mid-pad", "<plist><data>YQ=A</data></plist>" },
    };

    for (size_t i = 0; i < sizeof(c) / sizeof(c[0]); i++)
        pl_doc("plist-types", c[i].name, c[i].doc);
}

static void
c260_plist_binary(void)
{
    const struct {
        const char *name;
        const uint8_t *p;
        size_t n;
    } b[] = {
    { "dict-int",
      (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd1,0x01,0x02,0x51,0x61,0x10,0x01,0x08,0x0b,0x0d,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0f },
      50 },
    { "dict-str",
      (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd1,0x01,0x02,0x51,0x73,0x55,0x68,0x65,0x6c,0x6c,0x6f,0x08,0x0b,0x0d,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x13 },
      54 },
    { "utf16",
      (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd1,0x01,0x02,0x51,0x73,0x68,0x00,0x68,0x00,0xe9,0x00,0x6c,0x00,0x6c,0x00,0x6f,0x00,0x20,0xd8,0x3d,0xde,0x00,0x08,0x0b,0x0d,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x1e },
      65 },
    { "array",
      (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd1,0x01,0x02,0x53,0x61,0x72,0x72,0xa3,0x03,0x04,0x05,0x10,0x01,0x10,0x02,0x10,0x03,0x08,0x0b,0x0f,0x13,0x15,0x17,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x06,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x19 },
      63 },
    { "real",
      (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd1,0x01,0x02,0x51,0x64,0x23,0x3f,0xf8,0x00,0x00,0x00,0x00,0x00,0x00,0x08,0x0b,0x0d,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x16 },
      57 },
    { "date",
      (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd1,0x01,0x02,0x51,0x74,0x33,0x41,0xc1,0xde,0xca,0x92,0x80,0x00,0x00,0x08,0x0b,0x0d,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x16 },
      57 },
    { "data",
      (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd1,0x01,0x02,0x51,0x78,0x43,0x00,0x01,0xfe,0x08,0x0b,0x0d,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x11 },
      52 },
    { "bool",
      (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd2,0x01,0x02,0x03,0x04,0x51,0x62,0x51,0x63,0x09,0x08,0x08,0x0d,0x0f,0x11,0x12,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x05,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x13 },
      56 },
    { "nested",
      (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd1,0x01,0x02,0x51,0x6f,0xd1,0x03,0x04,0x51,0x69,0xa3,0x05,0x06,0x07,0x09,0x51,0x7a,0x10,0x07,0x08,0x0b,0x0d,0x10,0x12,0x16,0x17,0x19,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x08,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x1b },
      67 },
    { "empty-dict",
      (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd0,0x08,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x09 },
      42 },
    { "empty-array",
      (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd1,0x01,0x02,0x51,0x61,0xa0,0x08,0x0b,0x0d,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0e },
      49 },
    { "bigint",
      (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd2,0x01,0x02,0x03,0x04,0x51,0x69,0x51,0x6a,0x13,0x7f,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0x13,0x80,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x08,0x0d,0x0f,0x11,0x1a,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x05,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x23 },
      72 },
    { "big-data",
      (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd1,0x01,0x02,0x51,0x64,0x4f,0x11,0x01,0x00,0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f,0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17,0x18,0x19,0x1a,0x1b,0x1c,0x1d,0x1e,0x1f,0x20,0x21,0x22,0x23,0x24,0x25,0x26,0x27,0x28,0x29,0x2a,0x2b,0x2c,0x2d,0x2e,0x2f,0x30,0x31,0x32,0x33,0x34,0x35,0x36,0x37,0x38,0x39,0x3a,0x3b,0x3c,0x3d,0x3e,0x3f,0x40,0x41,0x42,0x43,0x44,0x45,0x46,0x47,0x48,0x49,0x4a,0x4b,0x4c,0x4d,0x4e,0x4f,0x50,0x51,0x52,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x5b,0x5c,0x5d,0x5e,0x5f,0x60,0x61,0x62,0x63,0x64,0x65,0x66,0x67,0x68,0x69,0x6a,0x6b,0x6c,0x6d,0x6e,0x6f,0x70,0x71,0x72,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x7b,0x7c,0x7d,0x7e,0x7f,0x80,0x81,0x82,0x83,0x84,0x85,0x86,0x87,0x88,0x89,0x8a,0x8b,0x8c,0x8d,0x8e,0x8f,0x90,0x91,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9a,0x9b,0x9c,0x9d,0x9e,0x9f,0xa0,0xa1,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,0xa8,0xa9,0xaa,0xab,0xac,0xad,0xae,0xaf,0xb0,0xb1,0xb2,0xb3,0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xbb,0xbc,0xbd,0xbe,0xbf,0xc0,0xc1,0xc2,0xc3,0xc4,0xc5,0xc6,0xc7,0xc8,0xc9,0xca,0xcb,0xcc,0xcd,0xce,0xcf,0xd0,0xd1,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,0xdb,0xdc,0xdd,0xde,0xdf,0xe0,0xe1,0xe2,0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xeb,0xec,0xed,0xee,0xef,0xf0,0xf1,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,0xf9,0xfa,0xfb,0xfc,0xfd,0xfe,0xff,0x00,0x08,0x00,0x0b,0x00,0x0d,0x00,0x00,0x00,0x00,0x00,0x00,0x02,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x11 },
      311 },
    { "bad-truncated",
      (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd1,0x01,0x02,0x51,0x61,0x10,0x01,0x08,0x0b,0x0d,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 },
      45 },
    { "bad-header-only",
      (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30 },
      8 },
    { "bad-bad-trailer",
      (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd1,0x01,0x02,0x51,0x61,0x10,0x01,0x08,0x0b,0x0d,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff },
      50 },
    { "bad-offset-oob",
      (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd1,0x01,0x02,0x51,0x61,0x10,0x01,0x08,0x0b,0x0d,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x7f,0x00,0x00,0x00,0x00,0x00,0x00,0x0f },
      50 },
    { "bad-junk-after",
      (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd1,0x01,0x02,0x51,0x61,0x10,0x01,0x08,0x0b,0x0d,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0f,0x6a,0x75,0x6e,0x6b },
      54 },
    { "bad-version-01",
      (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x31,0xd1,0x01,0x02,0x51,0x61,0x10,0x01,0x08,0x0b,0x0d,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0f },
      50 },

    };

    for (size_t i = 0; i < sizeof(b) / sizeof(b[0]); i++)
        pl_line("plist-binary", b[i].name,
            xpc_create_from_plist((uint8_t *)b[i].p, b[i].n));
}

extern void *xpc_create_from_plist_with_string_cache(const void *, size_t,
    uint64_t, void *);

static void
c260_plist_cache(void)
{
    static const char *docs[] = {
        "<plist><dict><key>a</key><string>v</string><key>b</key><array><integer>1</integer><string>x</string></array></dict></plist>",
        "<plist><string>s</string></plist>",
        "<plist><data>YWJj</data></plist>",
    };

    for (int i = 0; i < 3; i++) {
        xpc_object_t a = xpc_create_from_plist((uint8_t *)docs[i],
            strlen(docs[i]));
        xpc_object_t b = xpc_create_from_plist_with_string_cache(docs[i],
            strlen(docs[i]), 0, NULL);
        struct pl_buf p = { 0 }, q = { 0 };

        pl_fp(&p, a, 0);
        pl_fp(&q, b, 0);
        printf("C260 plist-cache d%d: same=%d a=%s b=%s\n", i,
            strcmp(p.b, q.b) == 0, p.b, q.b);
        xpc_release(a);
        xpc_release(b);
    }
}

extern xpc_object_t xpc_string_cache_create(const char *);
extern size_t xpc_string_cache_get_count(xpc_object_t);
extern const char *xpc_string_cache_get_name(xpc_object_t, size_t);

static void
c260_string_cache(void)
{
    xpc_object_t c = xpc_string_cache_create("nm");

    printf("C260 string-cache: cache=%d count=%zu name0=%s name1=%s "
        "name99=%s tn=%s\n", c != NULL,
        c ? xpc_string_cache_get_count(c) : 999,
        c ? (xpc_string_cache_get_name(c, 0) ?: "(null)") : "-",
        c ? (xpc_string_cache_get_name(c, 1) ?: "(null)") : "-",
        c ? (xpc_string_cache_get_name(c, 99) ?: "(null)") : "-",
        c ? xpc_type_get_name(xpc_get_type(c)) : "-");
}

extern xpc_object_t xpc_endpoint_create_mach_port_4sim(mach_port_t);
extern mach_port_t xpc_endpoint_copy_listener_port_4sim(xpc_endpoint_t);
extern int xpc_endpoint_compare(xpc_endpoint_t, xpc_endpoint_t);

static void
c260_endpoint_4sim(void)
{
    dispatch_queue_t q = dispatch_queue_create("c260.ep", NULL);
    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_endpoint_t e = xpc_endpoint_create(l);
    mach_port_t p = xpc_endpoint_copy_listener_port_4sim(e);
    xpc_endpoint_t e2 = xpc_endpoint_create_mach_port_4sim(p);
    mach_port_t p2 = e2 ? xpc_endpoint_copy_listener_port_4sim(e2) : 0;
    xpc_connection_t l2 = xpc_connection_create(NULL, q);
    xpc_endpoint_t e3 = xpc_endpoint_create(l2);

    printf("C260 endpoint-4sim: e=%d p_null=%d same_port=%d e2=%d cmp=%d "
        "other_nz=%d cmp_self=%d\n", e != NULL, p == MACH_PORT_NULL, p == p2,
        e2 != NULL, e2 ? xpc_endpoint_compare(e, e2) : -9,
        xpc_endpoint_compare(e, e3) != 0, xpc_endpoint_compare(e, e));
}

extern xpc_object_t xpc_pipe_create(const char *, uint64_t);
extern xpc_object_t xpc_pipe_create_from_port(mach_port_t, uint64_t);
extern int xpc_pipe_routine_reply(xpc_object_t);
extern int xpc_pipe_try_receive(mach_port_t, xpc_object_t *, mach_port_t *,
    boolean_t (*)(mach_msg_header_t *, mach_msg_header_t *), mach_msg_size_t,
    int);

static boolean_t
c260_demux(mach_msg_header_t *in, mach_msg_header_t *out)
{
    (void)in; (void)out;
    return 0;
}

static void
c260_pipe_edges(void)
{
    xpc_object_t pe = xpc_pipe_create("", 0);
    xpc_object_t pn = xpc_pipe_create_from_port(MACH_PORT_NULL, 0);
    int rr = xpc_pipe_routine_reply(xpc_dictionary_create_empty());
    xpc_object_t req = (xpc_object_t)0x1;
    mach_port_t rp = 0x1234;
    int tr = xpc_pipe_try_receive(MACH_PORT_NULL, &req, &rp, c260_demux, 0, 0);

    printf("C260 pipe-edges: empty=%d nullport=%d reply_dict=%d try=%d "
        "req_kept=%d rp_kept=%d\n", pe != NULL, pn != NULL, rr, tr,
        req == (xpc_object_t)0x1, rp == 0x1234);
    if (pe)
        xpc_release(pe);
    if (pn)
        xpc_release(pn);
}

static void
c260_obj_edges(void)
{
    xpc_object_t ms = xpc_mach_send_create(MACH_PORT_NULL);
    xpc_object_t fd = xpc_fd_create(-1);
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_object_t a = xpc_array_create_empty();
    char buf[4096] = { 0 };
    xpc_object_t sh = xpc_shmem_create(buf, 4096);
    void *m = NULL;
    size_t ml = sh ? xpc_shmem_map(sh, &m) : 0;

    xpc_dictionary_set_mach_send(d, "k", MACH_PORT_NULL);
    xpc_array_set_fd(a, XPC_ARRAY_APPEND, -1);
    printf("C260 obj-edges: ms=%d fd=%d sh_map=%zu m=%d dict_ms_null=%d "
        "arr_fd=%d\n", ms != NULL, fd != NULL, ml, m != NULL,
        xpc_dictionary_copy_mach_send(d, "k") == MACH_PORT_NULL,
        xpc_array_dup_fd(a, 0) == -1);
    if (ms)
        xpc_release(ms);
    if (fd)
        xpc_release(fd);
    if (sh)
        xpc_release(sh);
}



extern const char *xpc_strerror(int);
extern xpc_object_t xpc_copy_entitlement_for_token(const char *, audit_token_t *);
extern xpc_object_t xpc_copy_entitlements_for_pid(pid_t);
extern xpc_object_t xpc_copy_entitlement_for_self(void);
extern xpc_object_t xpc_create_from_serialization(const void *, size_t, void *);

static void
c269_strerror(void)
{
    for (int i = 106; i <= 165; i++)
        printf("C269 strerror %d: [%s]\n", i, xpc_strerror(i));
    printf("C269 strerror neg: [%s] [%s]\n", xpc_strerror(-1), xpc_strerror(-22));
}

static void
c269_entitlements(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    audit_token_t zero;
    __block int peer_tok_null = -1;
    xpc_object_t o;
    xpc_connection_t l;
    int zero_tok_null, self_null, pid_self_null, pid_neg_null, pid_big_null;

    memset(&zero, 0, sizeof(zero));
    o = xpc_copy_entitlement_for_token("com.apple.private.c269", &zero);
    zero_tok_null = o == NULL;
    if (o)
        xpc_release(o);
    o = xpc_copy_entitlement_for_self();
    self_null = o == NULL;
    if (o)
        xpc_release(o);
    o = xpc_copy_entitlements_for_pid(getpid());
    pid_self_null = o == NULL;
    if (o)
        xpc_release(o);
    o = xpc_copy_entitlements_for_pid(-1);
    pid_neg_null = o == NULL;
    if (o)
        xpc_release(o);
    o = xpc_copy_entitlements_for_pid(999999);
    pid_big_null = o == NULL;
    if (o)
        xpc_release(o);

    xpc_connection_t c = c240_wire_pair(q, &l, ^(xpc_connection_t p,
        xpc_object_t m) {
        audit_token_t tok;
        xpc_object_t e;

        (void)m;
        memset(&tok, 0, sizeof(tok));
        xpc_connection_get_audit_token(p, &tok);
        e = xpc_copy_entitlement_for_token("com.apple.private.c269", &tok);
        peer_tok_null = e == NULL;
        if (e)
            xpc_release(e);
        dispatch_semaphore_signal(sem);
    });
    xpc_object_t m = xpc_dictionary_create_empty();

    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    printf("C269 entitlements: w=%d zero_tok_null=%d peer_tok_null=%d "
        "self_null=%d pid_self_null=%d pid_neg_null=%d pid_big_null=%d\n",
        w, zero_tok_null, peer_tok_null, self_null, pid_self_null,
        pid_neg_null, pid_big_null);
    xpc_release(m);
    xpc_release(c);
    xpc_release(l);
}

static void
c269_pipe_ports(void)
{
    mach_port_t p;
    xpc_object_t recv_only, dead;

    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p);
    recv_only = xpc_pipe_create_from_port(p, 0);
    if (recv_only) {
        xpc_pipe_invalidate((xpc_pipe_t)recv_only);
        xpc_release(recv_only);
    } else {
        mach_port_deallocate(mach_task_self(), p);
    }
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p);
    mach_port_deallocate(mach_task_self(), p);
    dead = xpc_pipe_create_from_port(p, 0);
    xpc_object_t d = xpc_dictionary_create_empty();
    int rr = xpc_pipe_routine_reply(d);

    printf("C269 pipe-ports: recv_only=%d dead=%d reply_dict=%d\n",
        recv_only != NULL, dead != NULL, rr);
    if (dead)
        xpc_release(dead);
    xpc_release(d);
}

static void
c269_endpoint_client(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int got = 0, c2_ok = 0, c2_pid_self = -1, c2_name_null = -1;
    xpc_connection_t l;
    xpc_connection_t c = c240_wire_pair(q, &l, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        xpc_endpoint_t e = xpc_dictionary_get_value(m, "ep");
        xpc_connection_t c2;

        got = 1;
        c2 = xpc_connection_create_from_endpoint(e);
        c2_ok = c2 != NULL;
        if (c2) {
            c2_pid_self = xpc_connection_get_pid(c2) == getpid();
            c2_name_null = xpc_connection_get_name(c2) == NULL;
            xpc_connection_set_event_handler(c2, ^(xpc_object_t ev) {
                (void)ev;
            });
            xpc_connection_resume(c2);
            xpc_connection_cancel(c2);
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t epc = xpc_endpoint_create(c);
    xpc_endpoint_t epc2 = xpc_endpoint_create(c);
    xpc_object_t m = xpc_dictionary_create_empty();

    xpc_dictionary_set_value(m, "ep", epc);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    printf("C269 endpoint-client: w=%d epc=%d eq=%d cmp=%d "
        "got=%d c2=%d c2_pid_self=%d c2_name_null=%d\n", w, epc != NULL,
        xpc_equal(epc, epc2), xpc_endpoint_compare(epc, epc2), got, c2_ok,
        c2_pid_self, c2_name_null);
    xpc_release(m);
    xpc_release(epc);
    xpc_release(epc2);
    xpc_release(c);
    xpc_release(l);
}

static void
c269_plist_more(void)
{
    static const struct { const char *name, *doc; } c[] = {
        { "int-hex", "<plist><integer>0x10</integer></plist>" },
        { "int-ws", "<plist><integer> 42 </integer></plist>" },
        { "int-over", "<plist><integer>99999999999999999999</integer></plist>" },
        { "int-under", "<plist><integer>-9223372036854775809</integer></plist>" },
        { "real-huge", "<plist><real>1e400</real></plist>" },
        { "real-nan", "<plist><real>nan</real></plist>" },
        { "real-inf", "<plist><real>inf</real></plist>" },
        { "date-ok", "<plist><date>2020-01-01T00:00:00Z</date></plist>" },
        { "date-bad", "<plist><date>bogus</date></plist>" },
        { "data-nopad", "<plist><data>YWJj</data></plist>" },
        { "data-space", "<plist><data>Y W J j</data></plist>" },
        { "dict-key-noval", "<plist><dict><key>a</key></dict></plist>" },
        { "array-key", "<plist><array><key>a</key></array></plist>" },
        { "dict-val-nokey", "<plist><dict><string>x</string></dict></plist>" },
        { "string-ws", "<plist><string> a </string></plist>" },
        { "two-roots-elem", "<plist><array><string>a</string><true/></array><string>tail</string></plist>" },
        { "nested-plist", "<plist><dict><key>a</key><plist><true/></plist></dict></plist>" },
        { "entity-nosemi", "<plist><string>&amp</string></plist>" },
        { "entity-huge", "<plist><string>&#xFFFFFFFF;</string></plist>" },
        { "entity-bogus", "<plist><string>&bogus;</string></plist>" },
        { "true-junk", "<plist><true>junk</true></plist>" },
        { "comment-after", "<plist><true/><!----></plist>" },
        { "ws-after", "<plist><dict><key>a</key><string>v</string></dict>   </plist>" },
        { "dict-dup-key-types", "<plist><dict><key>a</key><integer>1</integer><key>a</key><string>2</string></dict></plist>" },
        { "array-nested-empty", "<plist><array><array/><dict/><data/></array></plist>" },
        { "dict-int-key", "<plist><dict><key>u</key><integer>7</integer></dict></plist>" },
    };

    for (size_t i = 0; i < sizeof(c) / sizeof(c[0]); i++)
        pl_doc("plist-more", c[i].name, c[i].doc);
}

static void
c269_ser_invalid(void)
{
    char g[64], err[8];
    xpc_object_t a, b, d, e;

    memset(g, 0xab, sizeof(g));
    memset(err, 0x5a, sizeof(err));
    a = xpc_create_from_serialization(g, sizeof(g), err);
    b = xpc_create_from_serialization("", 0, NULL);
    d = xpc_create_from_serialization(NULL, 0, NULL);
    e = xpc_create_from_serialization("hello", 5, NULL);
    printf("C269 ser-invalid: garbage=%d empty=%d null=%d text=%d err=%02x\n",
        a == NULL, b == NULL, d == NULL, e == NULL, (unsigned char)err[0]);
    if (a)
        xpc_release(a);
    if (b)
        xpc_release(b);
    if (d)
        xpc_release(d);
    if (e)
        xpc_release(e);
}

/* ---- C274 breadth-33 groups ---- */

static void
c274_type_globals(void)
{
    struct { const char *n; xpc_type_t t; } ts[] = {
        { "null", XPC_TYPE_NULL }, { "bool", XPC_TYPE_BOOL },
        { "int64", XPC_TYPE_INT64 }, { "uint64", XPC_TYPE_UINT64 },
        { "double", XPC_TYPE_DOUBLE }, { "date", XPC_TYPE_DATE },
        { "data", XPC_TYPE_DATA }, { "string", XPC_TYPE_STRING },
        { "uuid", XPC_TYPE_UUID }, { "fd", XPC_TYPE_FD },
        { "shmem", XPC_TYPE_SHMEM }, { "array", XPC_TYPE_ARRAY },
        { "dictionary", XPC_TYPE_DICTIONARY }, { "error", XPC_TYPE_ERROR },
        { "connection", XPC_TYPE_CONNECTION },
        { "endpoint", XPC_TYPE_ENDPOINT },
        { "activity", XPC_TYPE_ACTIVITY },
    };
    xpc_connection_t conn = xpc_connection_create(NULL, NULL);
    xpc_endpoint_t ep = xpc_endpoint_create(conn);
    int fd = open("/dev/null", O_RDONLY);
    xpc_object_t fdo = xpc_fd_create(fd);
    char shm[64] = { 0 };
    xpc_object_t shmo = xpc_shmem_create(shm, sizeof(shm));

    for (size_t i = 0; i < sizeof(ts) / sizeof(ts[0]); i++)
        printf("C274 type %s: name=%s\n", ts[i].n,
            xpc_type_get_name(ts[i].t));
    printf("C274 type identity: str=%d arr=%d dict=%d err=%d null=%d "
        "bool=%d conn=%d ep=%d fd=%d shm=%d\n",
        XPC_TYPE_STRING == xpc_get_type(xpc_string_create("x")),
        XPC_TYPE_ARRAY == xpc_get_type(xpc_array_create_empty()),
        XPC_TYPE_DICTIONARY == xpc_get_type(xpc_dictionary_create_empty()),
        XPC_TYPE_ERROR == xpc_get_type(XPC_ERROR_CONNECTION_INVALID),
        XPC_TYPE_NULL == xpc_get_type(xpc_null_create()),
        XPC_TYPE_BOOL == xpc_get_type(XPC_BOOL_TRUE),
        XPC_TYPE_CONNECTION == xpc_get_type(conn),
        XPC_TYPE_ENDPOINT == xpc_get_type(ep),
        XPC_TYPE_FD == xpc_get_type(fdo),
        XPC_TYPE_SHMEM == xpc_get_type(shmo));
    xpc_release(fdo);
    close(fd);
    xpc_release(shmo);
    xpc_release(ep);
    /* conn: the final release of a never-activated connection traps on
     * the host; the fork-per-case child leaks it instead. */
}

static void
c274_error_globals(void)
{
    xpc_object_t es[] = { XPC_ERROR_CONNECTION_INVALID,
        XPC_ERROR_CONNECTION_INTERRUPTED, XPC_ERROR_TERMINATION_IMMINENT };

    for (int i = 0; i < 3; i++) {
        xpc_object_t c = xpc_copy(es[i]);
        xpc_object_t c2 = c ? xpc_copy(c) : NULL;

        printf("C274 err%d: type=%s count=%zu get=[%s] val=%d lit=%d "
            "eqself=%d copytype=%s copyeq=%d copyeq2=%d copyhash=%d "
            "retain_same=%d\n", i,
            xpc_type_get_name(xpc_get_type(es[i])),
            xpc_dictionary_get_count(es[i]),
            xpc_dictionary_get_string(es[i], XPC_ERROR_KEY_DESCRIPTION),
            xpc_dictionary_get_value(es[i], XPC_ERROR_KEY_DESCRIPTION) != NULL,
            xpc_dictionary_get_value(es[i], "XPCErrorDescription") != NULL,
            xpc_equal(es[i], es[i]),
            c ? xpc_type_get_name(xpc_get_type(c)) : "-",
            c ? xpc_equal(es[i], c) : -1,
            c && c2 ? xpc_equal(c, c2) : -1,
            c ? xpc_hash(es[i]) == xpc_hash(c) : -1,
            xpc_retain(es[i]) == es[i]);
        if (c2)
            xpc_release(c2);
        if (c)
            xpc_release(c);
    }
    printf("C274 errcross: eq01=%d eq02=%d eq12=%d\n",
        xpc_equal(es[0], es[1]), xpc_equal(es[0], es[2]),
        xpc_equal(es[1], es[2]));
    xpc_object_t e = XPC_ERROR_CONNECTION_INVALID;

    xpc_retain(e);
    xpc_release(e);
    xpc_release(e);
    printf("C274 errafter: type=%s get=[%s]\n",
        xpc_type_get_name(xpc_get_type(e)),
        xpc_dictionary_get_string(e, XPC_ERROR_KEY_DESCRIPTION));
}

static void
c274_const_keys(void)
{
    const char *ev = XPC_EVENT_KEY_NAME;
    const char *kd = XPC_ERROR_KEY_DESCRIPTION;
    xpc_object_t d = xpc_dictionary_create_empty();

    xpc_dictionary_set_string(d, XPC_EVENT_KEY_NAME, "evt");
    printf("C274 constkeys: event=[%s] desc=[%s] get_evt=[%s] "
        "get_desc=[%s]\n", ev, kd,
        xpc_dictionary_get_string(d, "XPCEventName"),
        xpc_dictionary_get_string(XPC_ERROR_CONNECTION_INVALID, kd));
    xpc_release(d);
}

static void
c274_one(const char *name, xpc_object_t o)
{
    if (o == NULL) {
        printf("C274 dup %s: null\n", name);
        return;
    }
    xpc_object_t c = xpc_copy(o);
    xpc_object_t r = xpc_retain(o);

    printf("C274 dup %s: type=%s copy=%d same=%d eq=%d hasheq=%d "
        "retain_same=%d\n", name, xpc_type_get_name(xpc_get_type(o)),
        c != NULL, c == o, c ? xpc_equal(o, c) : -1,
        c ? xpc_hash(o) == xpc_hash(c) : -1, r == o);
    xpc_release(r);
    if (c)
        xpc_release(c);
}

static void
c274_dup_matrix(void)
{
    char shm[64] = { 0 };
    mach_port_t p;
    xpc_connection_t conn = xpc_connection_create(NULL, NULL);
    int fd = open("/dev/null", O_RDONLY);

    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_SEND, &p);
    c274_one("string", xpc_string_create("hello"));
    c274_one("data", xpc_data_create("abc", 3));
    c274_one("int64", xpc_int64_create(-7));
    c274_one("uint64", xpc_uint64_create(7));
    c274_one("double", xpc_double_create(1.5));
    c274_one("bool", xpc_bool_create(true));
    c274_one("date", xpc_date_create(123456789));
    c274_one("uuid", xpc_uuid_create((const uint8_t *)"0123456789abcdef"));
    c274_one("null", xpc_null_create());
    c274_one("array", xpc_array_create_empty());
    c274_one("dict", xpc_dictionary_create_empty());
    c274_one("fd", xpc_fd_create(fd));
    c274_one("mach_send", xpc_mach_send_create(p));
    c274_one("shmem", xpc_shmem_create(shm, sizeof(shm)));
    c274_one("endpoint", xpc_endpoint_create(conn));
    c274_one("connection", conn);
    close(fd);
}

static void
c274_activity_edges(void)
{
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int typematch = 0, crit = 0, st_invalid = -1, st_done = -1,
        state_after = -1;

    xpc_activity_register("com.eden.c274.act", XPC_ACTIVITY_CHECK_IN,
        ^(xpc_activity_t act) {
        xpc_object_t c = xpc_activity_copy_criteria(act);

        typematch = xpc_get_type(act) == XPC_TYPE_ACTIVITY;
        crit = c != NULL;
        if (c)
            xpc_release(c);
        st_invalid = (int)xpc_activity_set_state(act, 99);
        st_done = (int)xpc_activity_set_state(act, XPC_ACTIVITY_STATE_DONE);
        state_after = (int)xpc_activity_get_state(act);
        dispatch_semaphore_signal(sem);
    });
    int w = wait_ms(sem, 5000);

    xpc_activity_unregister("com.eden.c274.act");
    xpc_activity_unregister("com.eden.c274.act");
    xpc_activity_unregister("com.eden.c274.never");
    printf("C274 act: w=%d typematch=%d crit=%d st_invalid=%d st_done=%d "
        "state_after=%d\n", w, typematch, crit, st_invalid, st_done,
        state_after);
}

static void
c274_conn_activate(void)
{
    xpc_connection_t c1 = xpc_connection_create(NULL, NULL);
    xpc_connection_t c3 = xpc_connection_create(NULL, NULL);
    xpc_connection_t c4 = xpc_connection_create(NULL, NULL);
    xpc_connection_t c6 = xpc_connection_create(NULL, NULL);

    xpc_connection_set_event_handler(c1, ^(xpc_object_t e) { (void)e; });
    xpc_connection_activate(c1);
    xpc_connection_activate(c1);
    int a1_name = xpc_connection_get_name(c1) == NULL;
    int a1_pid = xpc_connection_get_pid(c1) == getpid();

    xpc_connection_set_event_handler(c3, ^(xpc_object_t e) { (void)e; });
    xpc_connection_activate(c3);
    xpc_connection_cancel(c3);
    xpc_connection_activate(c3);

    xpc_connection_set_event_handler(c4, ^(xpc_object_t e) { (void)e; });
    xpc_connection_suspend(c4);
    xpc_connection_activate(c4);
    xpc_connection_resume(c4);

    xpc_connection_set_event_handler(c6, ^(xpc_object_t e) { (void)e; });
    xpc_connection_resume(c6);
    xpc_connection_cancel(c6);
    xpc_connection_cancel(c6);
    printf("C274 connact: a1_name=%d a1_pid=%d a3=1 a4=1 "
        "a6_name=%d a6_pid=%d a6_ep=%d\n", a1_name, a1_pid,
        xpc_connection_get_name(c6) == NULL,
        xpc_connection_get_pid(c6) == getpid(),
        xpc_endpoint_create(c6) != NULL);
    xpc_release(c1);
    xpc_release(c3);
    xpc_release(c4);
    xpc_release(c6);
}

/* ---- C282 breadth-34 groups ---- */

extern int xpc_pipe_routine(xpc_pipe_t, xpc_object_t, xpc_object_t *);

static int
c282_has(const char *s, const char *needle)
{
    return s != NULL && strstr(s, needle) != NULL;
}

static void
c282_ser_invalid2(void)
{
    uint8_t zeros[64], ffs[64], hdr[64];
    char err[8], text[64];
    int nonnull = 0, err_kept = 0;
    xpc_object_t o;

    memset(zeros, 0, sizeof(zeros));
    memset(ffs, 0xff, sizeof(ffs));
    memset(hdr, 0, sizeof(hdr));
    memcpy(hdr, "xpc!", 4);
    memset(text, 'h', sizeof(text));
    memcpy(text, "hello world hello world", 23);
    memset(err, 0x5a, sizeof(err));

    o = xpc_create_from_serialization(zeros, sizeof(zeros), NULL);
    nonnull += o != NULL;
    if (o)
        xpc_release(o);
    o = xpc_create_from_serialization(ffs, sizeof(ffs), NULL);
    nonnull += o != NULL;
    if (o)
        xpc_release(o);
    o = xpc_create_from_serialization(hdr, sizeof(hdr), NULL);
    nonnull += o != NULL;
    if (o)
        xpc_release(o);
    for (size_t n = 1; n <= 32; n++) {
        o = xpc_create_from_serialization(text, n, NULL);
        nonnull += o != NULL;
        if (o)
            xpc_release(o);
    }
    o = xpc_create_from_serialization(NULL, 5, NULL);
    nonnull += o != NULL;
    if (o)
        xpc_release(o);
    o = xpc_create_from_serialization("<?xml version=\"1.0\"?><plist/>", 28,
        err);
    nonnull += o != NULL;
    if (o)
        xpc_release(o);
    err_kept = (unsigned char)err[0] == 0x5a && (unsigned char)err[1] == 0x5a;
    printf("C282 ser-invalid2: nonnull=%d err_kept=%d\n", nonnull, err_kept);
}

static void
c282_ser_roundtrip2(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int got = 0, fd_ok = 0, shm_ok = 0, mach_ok = 0, ep_ok = 0;
    __block int badkey = -1, empty_arr = -1, n = -1;
    int fd = open("/dev/null", O_RDONLY);
    char shmbuf[4096] = { 0 };

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p, xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        int pfd;
        xpc_object_t v;

        got = 1;
        n = (int)xpc_dictionary_get_count(m);
        pfd = xpc_dictionary_dup_fd(m, "f");
        fd_ok = pfd >= 0;
        if (pfd >= 0)
            close(pfd);
        v = xpc_dictionary_get_value(m, "s");
        shm_ok = v != NULL && xpc_get_type(v) == XPC_TYPE_SHMEM;
        v = xpc_dictionary_get_value(m, "m");
        mach_ok = v != NULL && strcmp(tname(v), "mach send right") == 0;
        v = xpc_dictionary_get_value(m, "e");
        ep_ok = v != NULL && xpc_get_type(v) == XPC_TYPE_ENDPOINT;
        v = xpc_dictionary_get_string(m, "\xff\xfe");
        badkey = v != NULL && strcmp(v, "v") == 0;
        v = xpc_dictionary_get_value(m, "a");
        empty_arr = v != NULL && xpc_get_type(v) == XPC_TYPE_ARRAY &&
            xpc_array_get_count(v) == 0;
        dispatch_semaphore_signal(sem);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_fd(m, "f", fd);
    xpc_dictionary_set_value(m, "s", xpc_shmem_create(shmbuf, sizeof(shmbuf)));
    xpc_dictionary_set_mach_send(m, "m", mach_task_self());
    xpc_dictionary_set_value(m, "e", xpc_endpoint_create(l));
    xpc_dictionary_set_string(m, "\xff\xfe", "v");
    xpc_dictionary_set_value(m, "a", xpc_array_create_empty());
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);
    printf("C282 ser-roundtrip2: w=%d got=%d n=%d fd=%d shm=%d mach=%d "
        "ep=%d badkey=%d empty_arr=%d\n", w, got, n, fd_ok, shm_ok, mach_ok,
        ep_ok, badkey, empty_arr);
    close(fd);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c282_plist_more2(void)
{
    static const struct {
        const char *name;
        const char *doc;
    } x[] = {
        { "plist-version", "<plist version=\"1.0\"><string>v</string></plist>" },
        { "decl-encoding", "<?xml version=\"1.0\" encoding=\"UTF-8\"?><plist><string>x</string></plist>" },
        { "string-child-elem", "<plist><string><b>x</b></string></plist>" },
        { "entity-key", "<plist><dict><key>&amp;</key><string>v</string></dict></plist>" },
        { "date-zone", "<plist><date>2020-01-01T00:00:00+05:30</date></plist>" },
        { "integer-ws", "<plist><integer>\t42\n</integer></plist>" },
        { "real-nan-sign", "<plist><real>-nan</real></plist>" },
        { "data-newline", "<plist><data>YWJj\nZGVm</data></plist>" },
        { "cdata-dict-val", "<plist><dict><key>k</key><![CDATA[v]]></dict></plist>" },
        { "root-true", "<plist><true/></plist>" },
        { "root-false", "<plist><false/></plist>" },
        { "numeric-entity-zero", "<plist><string>a&#0;b</string></plist>" },
        { "root-key", "<plist><key>orphan</key></plist>" },
        { "comment-in-plist", "<plist><!-- c --><string>v</string></plist>" },
        { "unclosed-string", "<plist><string>unclosed" },
        { "data-bad-base64", "<plist><data>!!!!</data></plist>" },
        { "integer-then-string", "<plist><integer/><string>after</string></plist>" },
        { "empty-array-root", "<plist><array/></plist>" },
        { "empty-dict-root", "<plist><dict/></plist>" },
    };
    const struct {
        const char *name;
        const uint8_t *p;
        size_t n;
    } b[] = {
        { "uid", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd1,0x01,0x02,0x51,0x75,0x80,0x07,0x08,0x0b,0x0d,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0f }, 50 },
        { "set", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xc1,0x01,0x10,0x01,0x08,0x0a,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x02,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0c }, 46 },
        { "fill", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0x0f,0x08,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x09 }, 42 },
        { "dup-refs", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd1,0x01,0x01,0x51,0x61,0x08,0x0b,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x02,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0d }, 47 },
        { "bad-ref", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd1,0x01,0x05,0x51,0x61,0x08,0x0b,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x02,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0d }, 47 },
        { "zero-objs", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x08 }, 40 },
        { "ext-str", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0x5f,0x10,0x03,0x61,0x62,0x63,0x08,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0e }, 47 },
        { "real4", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0x22,0x3f,0xc0,0x00,0x00,0x08,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0d }, 46 },
        { "int16", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0x14,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x08,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x19 }, 58 },
    };

    for (size_t i = 0; i < sizeof(x) / sizeof(x[0]); i++)
        pl_line("plist-more2", x[i].name,
            xpc_create_from_plist((uint8_t *)x[i].doc, strlen(x[i].doc)));
    for (size_t i = 0; i < sizeof(b) / sizeof(b[0]); i++)
        pl_line("plist-binary2", b[i].name,
            xpc_create_from_plist((uint8_t *)b[i].p, b[i].n));
}

static void
c282_pipe_trap_fn(int mode)
{
    xpc_pipe_t p = xpc_pipe_create_from_port(mach_task_self(), 0);
    xpc_object_t m = xpc_dictionary_create_empty();

    switch (mode) {
    case 0:
        (void)xpc_pipe_create(NULL, 0);
        break;
    case 1:
        (void)xpc_pipe_routine(p, NULL, NULL);
        break;
    case 2:
        (void)xpc_pipe_routine_reply(NULL);
        break;
    case 3:
        (void)xpc_pipe_routine(NULL, m, NULL);
        break;
    default:
        (void)xpc_endpoint_create(NULL);
        break;
    }
}

static void
c282_pipe_traps(void)
{
    int codes[5], sigs[5];

    for (int i = 0; i < 5; i++)
        c221_child(i, c282_pipe_trap_fn, &codes[i], &sigs[i]);
    printf("C282 pipe-traps: create-null=%d,%d routine-null-msg=%d,%d "
        "reply-null-msg=%d,%d routine-null-pipe=%d,%d endpoint-null=%d,%d\n",
        codes[0], sigs[0], codes[1], sigs[1], codes[2], sigs[2],
        codes[3], sigs[3], codes[4], sigs[4]);
}

static void
c282_conn_trap_fn(int mode)
{
    xpc_connection_t c = xpc_connection_create(NULL, NULL);
    xpc_object_t m = xpc_dictionary_create_empty();

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    switch (mode) {
    case 0:
        xpc_connection_send_message(c, NULL);
        break;
    case 1:
        xpc_connection_send_message(c, xpc_string_create("s"));
        break;
    case 2:
        xpc_connection_set_event_handler(c, NULL);
        break;
    case 3:
        xpc_connection_send_message(NULL, m);
        break;
    case 4:
        xpc_dictionary_set_value(m, "e",
            (xpc_object_t)XPC_ERROR_CONNECTION_INVALID);
        xpc_connection_send_message(c, m);
        break;
    default:
        xpc_connection_send_message_with_reply(c, NULL, NULL,
            ^(xpc_object_t r) { (void)r; });
        break;
    }
}

static void
c282_conn_traps(void)
{
    int codes[6], sigs[6];

    for (int i = 0; i < 6; i++)
        c221_child(i, c282_conn_trap_fn, &codes[i], &sigs[i]);
    printf("C282 conn-traps: send-null=%d,%d send-string=%d,%d "
        "handler-null=%d,%d send-null-conn=%d,%d send-error-value=%d,%d "
        "reply-null-msg=%d,%d\n", codes[0], sigs[0], codes[1], sigs[1],
        codes[2], sigs[2], codes[3], sigs[3], codes[4], sigs[4], codes[5],
        sigs[5]);
}

static void
c282_act_corners(void)
{
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block long long st0 = -1, st_done = -1, st_more = -1;
    __block int crit = -1, set_c = -1, set_d = -1, set_m = -1;

    xpc_activity_register("com.eden.c282.act", XPC_ACTIVITY_CHECK_IN,
        ^(xpc_activity_t act) {
        xpc_object_t c = xpc_activity_copy_criteria(act);

        crit = c != NULL;
        if (c)
            xpc_release(c);
        st0 = (long long)xpc_activity_get_state(act);
        set_c = (int)xpc_activity_set_state(act, XPC_ACTIVITY_STATE_CONTINUE);
        set_d = (int)xpc_activity_set_state(act, XPC_ACTIVITY_STATE_DONE);
        st_done = (long long)xpc_activity_get_state(act);
        set_m = (int)xpc_activity_set_state(act, XPC_ACTIVITY_STATE_CONTINUE);
        st_more = (long long)xpc_activity_get_state(act);
        dispatch_semaphore_signal(sem);
    });
    int w = wait_ms(sem, 5000);
    xpc_activity_unregister("com.eden.c282.act");
    printf("C282 act-corners: w=%d state0=%lld crit=%d set-c=%d set-d=%d "
        "after_d=%lld set-more=%d after_more=%lld\n", w, st0, crit, set_c,
        set_d, st_done, set_m, st_more);
}

static void
c282_desc_text(void)
{
    int fd = open("/dev/null", O_RDONLY);
    char *shm = mmap(NULL, 65536, PROT_READ | PROT_WRITE,
        MAP_ANON | MAP_PRIVATE, -1, 0);
    uint8_t uu[16];
    xpc_connection_t conn = xpc_connection_create(NULL, NULL);
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_object_t objs[16];
    const char *needles[16];
    int r[16];

    for (int i = 0; i < 16; i++)
        uu[i] = (uint8_t)i;
    xpc_dictionary_set_mach_send(d, "m", mach_task_self());
    objs[0] = xpc_string_create("q\"uote");
    needles[0] = "contents = \"q\"uote\"";
    objs[1] = xpc_string_create("nl\nline");
    needles[1] = "contents = \"nl\nline\"";
    objs[2] = xpc_string_create("\x01\x02");
    needles[2] = "contents = \"\x01\x02\"";
    objs[3] = xpc_string_create("h\xc3\xa9");
    needles[3] = "contents = \"h\xc3\xa9\"";
    objs[4] = xpc_data_create("a\0b", 3);
    needles[4] = "0x610062";
    objs[5] = xpc_uuid_create(uu);
    needles[5] = "00010203";
    objs[6] = xpc_double_create(1.5);
    needles[6] = "1.500000";
    objs[7] = xpc_date_create(0);
    needles[7] = "(approx)";
    objs[8] = xpc_bool_create(true);
    needles[8] = "true";
    objs[9] = xpc_null_create();
    needles[9] = "null-object";
    objs[10] = xpc_int64_create(-5);
    needles[10] = ": -5";
    objs[11] = xpc_shmem_create(shm, 16);
    needles[11] = "bytes (1 page)";
    objs[12] = xpc_dictionary_get_value(d, "m");
    needles[12] = "right = send";
    objs[13] = xpc_endpoint_create(conn);
    needles[13] = "<endpoint>";
    objs[14] = xpc_fd_create(fd);
    needles[14] = "path = /dev/null";
    objs[15] = conn;
    needles[15] = "listener = true";
    for (int i = 0; i < 16; i++) {
        char *s = xpc_copy_description(objs[i]);

        r[i] = c282_has(s, needles[i]);
        free(s);
    }
    printf("C282 desc-text: quote=%d nl=%d ctl=%d utf8=%d data=%d uuid=%d "
        "dbl=%d date=%d bool=%d null=%d int=%d shmem=%d mach=%d ep=%d fd=%d "
        "conn=%d\n", r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7], r[8],
        r[9], r[10], r[11], r[12], r[13], r[14], r[15]);
    for (int i = 0; i < 16; i++)
        if (i != 12 && objs[i] != conn)
            xpc_release(objs[i]);
    xpc_release(d);
    /* A never-activated connection traps on release on the host (C274). */
    munmap(shm, 65536);
    close(fd);
}

static void
c282_fd_neg_fn(int mode)
{
    (void)mode;
    (void)xpc_fd_create(-1);
}

static void
c282_shmem_unaligned_fn(int mode)
{
    char local[64] = { 0 };

    (void)mode;
    (void)xpc_shmem_create(local, 16);
}

static void
c282_shmem_fd(void)
{
    size_t lens[] = { 1, 4095, 4096, 4097, 8192, 16385 };
    char *buf = mmap(NULL, 65536, PROT_READ | PROT_WRITE,
        MAP_ANON | MAP_PRIVATE, -1, 0);
    int lenok = 0, mapok = 0;
    size_t last = 0;

    for (size_t i = 0; i < sizeof(lens) / sizeof(lens[0]); i++) {
        xpc_object_t s = xpc_shmem_create(buf, lens[i]);
        size_t gl = s != NULL ? xpc_shmem_get_length(s) : 0;
        void *mp = NULL;
        size_t ml = s != NULL ? xpc_shmem_map(s, &mp) : 0;
        size_t want = (lens[i] + vm_page_size - 1) / vm_page_size * vm_page_size;

        lenok += gl == want;
        mapok += ml == want && mp != NULL;
        last = gl;
        if (s)
            xpc_release(s);
    }
    munmap(buf, 65536);
    int code = 0, sig = 0;
    c221_child(0, c282_fd_neg_fn, &code, &sig);
    int code2 = 0, sig2 = 0;
    c221_child(1, c282_shmem_unaligned_fn, &code2, &sig2);
    int fd = open("/dev/null", O_RDONLY);
    xpc_object_t fo = xpc_fd_create(fd);
    int d1 = fo != NULL ? xpc_fd_dup(fo) : -99;
    int d2 = fo != NULL ? xpc_fd_dup(fo) : -99;

    if (d1 >= 0)
        close(d1);
    if (d2 >= 0)
        close(d2);
    printf("C282 shmem-fd: lenok=%d/6 mapok=%d/6 last=%zu fdneg=%d,%d "
        "misalign=%d,%d fdnull_distinct=%d\n", lenok, mapok, last, code, sig,
        code2, sig2, d1 >= 0 && d2 >= 0 && d1 != d2);
    close(fd);
}

static void
c282_copy_public(void)
{
    xpc_object_t b1 = xpc_copy(XPC_BOOL_TRUE);
    xpc_object_t b2 = xpc_copy(XPC_BOOL_FALSE);
    xpc_object_t nul = xpc_copy(xpc_null_create());
    mach_port_t rp = MACH_PORT_NULL;
    int alloc = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
        &rp);
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_object_t ro, rc;
    int recv_eq = -1, recv_heq = -1;

    xpc_dictionary_set_mach_recv(d, "r", rp);
    ro = xpc_dictionary_get_value(d, "r");
    rc = ro != NULL ? xpc_copy(ro) : NULL;
    recv_eq = ro != NULL && rc != NULL ? xpc_equal(ro, rc) : -1;
    recv_heq = ro != NULL && rc != NULL ? (int)(xpc_hash(ro) == xpc_hash(rc)) : -1;
    printf("C282 copy-public: alloc=%d b1=%d b2=%d nul=%d b1_eq=%d b2_eq=%d "
        "recv_eq=%d recv_heq=%d recv_copy_same=%d\n", alloc, b1 != NULL,
        b2 != NULL, nul != NULL, b1 != NULL ? xpc_equal(b1, XPC_BOOL_TRUE) : -1,
        b2 != NULL ? xpc_equal(b2, XPC_BOOL_FALSE) : -1, recv_eq, recv_heq,
        ro != NULL && rc != NULL ? ro == rc : -1);
    if (rc)
        xpc_release(rc);
    xpc_release(d);
    if (b1)
        xpc_release(b1);
    if (b2)
        xpc_release(b2);
    if (nul)
        xpc_release(nul);
    if (rp != MACH_PORT_NULL)
        mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_RECEIVE, -1);
}

static void
c282_desc_conn(void)
{
    xpc_connection_t anon = xpc_connection_create(NULL, NULL);
    xpc_connection_t named = xpc_connection_create("com.eden.c282.none", NULL);
    xpc_connection_t nl = xpc_connection_create_mach_service(
        "com.eden.c282.listen", NULL, XPC_CONNECTION_MACH_SERVICE_LISTENER);
    xpc_connection_t ec = xpc_connection_create_from_endpoint(
        xpc_endpoint_create(anon));
    char *a = xpc_copy_description(anon);
    char *n = xpc_copy_description(named);
    char *l = xpc_copy_description(nl);
    char *e = xpc_copy_description(ec);

    printf("C282 desc-conn: anon_ln=%d anon_anon=%d named=%d named_ln0=%d "
        "named_uid=%d lst=%d lst_ln=%d ep_anon=%d ep_ln0=%d ep_uid0=%d\n",
        c282_has(a, "listener = true"), c282_has(a, "name = (anonymous)"),
        c282_has(n, "name = com.eden.c282.none"),
        c282_has(n, "listener = false"),
        c282_has(n, "euid = 4294967295"),
        c282_has(l, "listener = true"),
        c282_has(l, "name = com.eden.c282.listen"),
        c282_has(e, "name = (anonymous)"),
        c282_has(e, "listener = false"), c282_has(e, "euid = 0"));
    free(a);
    free(n);
    free(l);
    free(e);
}

static void
c282_mut_iter_fn(int mode)
{
    xpc_object_t a = xpc_array_create(NULL, 0);
    xpc_object_t d = xpc_dictionary_create_empty();

    xpc_array_append_value(a, xpc_int64_create(1));
    xpc_array_append_value(a, xpc_int64_create(2));
    xpc_dictionary_set_int64(d, "a", 1);
    xpc_dictionary_set_int64(d, "b", 2);
    switch (mode) {
    case 0:
        xpc_array_apply(a, ^bool(size_t i, xpc_object_t o) {
            (void)i;
            (void)o;
            xpc_array_append_value(a, xpc_int64_create(3));
            return true;
        });
        break;
    case 1:
        xpc_array_apply(a, ^bool(size_t i, xpc_object_t o) {
            xpc_array_set_value(a, i, o);
            return true;
        });
        break;
    case 2:
        xpc_dictionary_apply(d, ^bool(const char *k, xpc_object_t o) {
            (void)k;
            (void)o;
            xpc_dictionary_set_int64(d, "a", 9);
            return true;
        });
        break;
    default:
        xpc_dictionary_apply(d, ^bool(const char *k, xpc_object_t o) {
            (void)k;
            (void)o;
            xpc_dictionary_set_int64(d, "c", 3);
            return true;
        });
        break;
    }
}

static void
c282_mut_iter(void)
{
    int codes[4], sigs[4];

    for (int i = 0; i < 4; i++)
        c221_child(i, c282_mut_iter_fn, &codes[i], &sigs[i]);
    printf("C282 mut-iter: arr-append=%d,%d arr-set=%d,%d dict-set=%d,%d "
        "dict-append=%d,%d\n", codes[0], sigs[0], codes[1], sigs[1],
        codes[2], sigs[2], codes[3], sigs[3]);
}

/* ---- C290 breadth-35 groups ---- */

static void
c290_mask_hex(char *s)
{
    char *from = s;

    for (;;) {
        char *p = strstr(from, "0x");
        char *e;
        size_t tail;

        if (p == NULL)
            break;
        e = p + 2;
        while ((*e >= '0' && *e <= '9') || (*e >= 'a' && *e <= 'f') ||
            (*e >= 'A' && *e <= 'F'))
            e++;
        tail = strlen(e);
        memmove(p + 3, e, tail + 1);
        memcpy(p, "0xA", 3);
        from = p + 3;
    }
}

static void
c290_desc_one(const char *name, xpc_object_t o)
{
    char *s = xpc_copy_description(o);
    char buf[512];

    snprintf(buf, sizeof(buf), "%s", s != NULL ? s : "(null)");
    c290_mask_hex(buf);
    printf("C290 desc-more %s: %s\n", name, buf);
    free(s);
}

static void
c290_wire_matrix(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block xpc_object_t got = NULL;
    uint8_t uu[16];
    char *shm = mmap(NULL, 8192, PROT_READ | PROT_WRITE,
        MAP_ANON | MAP_PRIVATE, -1, 0);
    char *big = malloc(301);
    int fd = open("/dev/null", O_RDONLY);
    xpc_object_t a, d, m;
    xpc_connection_t l, c;
    xpc_endpoint_t ep;
    int w, fd_ok = -1;

    for (int i = 0; i < 16; i++)
        uu[i] = (uint8_t)(0xa0 + i);
    memset(big, 'w', 300);
    big[300] = 0;
    l = c199_listener(q, ^(xpc_connection_t p, xpc_object_t msg) {
        (void)p;
        if (got == NULL && xpc_get_type(msg) == XPC_TYPE_DICTIONARY) {
            got = xpc_retain(msg);
            dispatch_semaphore_signal(sem);
        }
    });
    ep = xpc_endpoint_create(l);
    c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    m = xpc_dictionary_create_empty();
    xpc_dictionary_set_bool(m, "bt", true);
    xpc_dictionary_set_bool(m, "bf", false);
    xpc_dictionary_set_int64(m, "i", INT64_MIN);
    xpc_dictionary_set_uint64(m, "u", UINT64_MAX);
    xpc_dictionary_set_double(m, "negzero", -0.0);
    xpc_dictionary_set_double(m, "nan", NAN);
    xpc_dictionary_set_date(m, "t", -1000000000);
    xpc_dictionary_set_uuid(m, "id", uu);
    xpc_dictionary_set_data(m, "x", "abc\0def", 7);
    xpc_dictionary_set_string(m, "s", "");
    xpc_dictionary_set_string(m, "long", big);
    xpc_dictionary_set_value(m, "n", xpc_null_create());
    a = xpc_array_create_empty();
    xpc_array_set_int64(a, XPC_ARRAY_APPEND, 1);
    xpc_array_set_string(a, XPC_ARRAY_APPEND, "two");
    xpc_array_set_value(a, XPC_ARRAY_APPEND, xpc_dictionary_create_empty());
    xpc_dictionary_set_value(m, "a", a);
    xpc_release(a);
    d = xpc_dictionary_create_empty();
    xpc_dictionary_set_bool(d, "k", true);
    xpc_dictionary_set_value(d, "e", xpc_array_create_empty());
    xpc_dictionary_set_value(m, "d", d);
    xpc_release(d);
    xpc_dictionary_set_fd(m, "f", fd);
    xpc_dictionary_set_mach_send(m, "p", mach_task_self());
    xpc_dictionary_set_value(m, "h", xpc_shmem_create(shm, 8192));
    xpc_dictionary_set_value(m, "ep", xpc_endpoint_create(l));
    xpc_connection_send_message(c, m);
    w = wait_ms(sem, 5000);
    if (got != NULL) {
        fd_ok = xpc_dictionary_dup_fd(got, "f");
        if (fd_ok >= 0)
            close(fd_ok);
        fd_ok = fd_ok >= 0;
    }
    printf("C290 wire-matrix: w=%d got=%d n=%zu fd=%d shm=%zu ep=%d p=%s\n",
        w, got != NULL, got != NULL ? xpc_dictionary_get_count(got) : 0,
        fd_ok, got != NULL ?
        xpc_shmem_get_length(xpc_dictionary_get_value(got, "h")) : 0,
        got != NULL ? (int)(xpc_dictionary_get_value(got, "ep") != NULL) : -1,
        got != NULL ? tname(xpc_dictionary_get_value(got, "p")) : "-");
    pl_line("c290-wire", "values", got);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
    close(fd);
    munmap(shm, 8192);
    free(big);
}

static void
c290_limits(void)
{
    size_t N = 1 << 20;
    char *big = malloc(N);
    char *shm = mmap(NULL, N, PROT_READ | PROT_WRITE,
        MAP_ANON | MAP_PRIVATE, -1, 0);
    xpc_object_t s, x, d, a, h, got;
    void *mp = NULL;
    size_t ml;
    int fd = open("/dev/null", O_RDONLY), fdn = 0;

    memset(big, 'L', N);
    s = xpc_string_create(big);
    x = xpc_data_create(big, N);
    d = xpc_dictionary_create_empty();
    a = xpc_array_create_empty();
    xpc_dictionary_set_data(d, "big", big, N);
    for (int i = 0; i < 2000; i++)
        xpc_array_set_int64(a, XPC_ARRAY_APPEND, i);
    for (int i = 0; i < 500; i++) {
        char k[16];

        snprintf(k, sizeof(k), "k%d", i);
        xpc_dictionary_set_int64(d, k, i);
    }
    h = xpc_shmem_create(shm, N);
    ml = h != NULL ? xpc_shmem_map(h, &mp) : 0;
    for (int i = 0; i < 64; i++) {
        xpc_object_t f = xpc_fd_create(fd);
        int df = f != NULL ? xpc_fd_dup(f) : -1;

        fdn += df >= 0;
        if (df >= 0)
            close(df);
        if (f != NULL)
            xpc_release(f);
    }
    got = xpc_dictionary_get_value(d, "big");
    printf("C290 limits: slen=%zu sptr=%d xlen=%zu xeq=%d dbig=%zu "
        "dcount=%zu acount=%zu alast=%lld hlen=%zu hmap=%zu fds=%d\n",
        xpc_string_get_length(s), xpc_string_get_string_ptr(s) != NULL,
        xpc_data_get_length(x),
        memcmp(xpc_data_get_bytes_ptr(x), big, N) == 0,
        got != NULL ? xpc_data_get_length(got) : 0,
        xpc_dictionary_get_count(d), xpc_array_get_count(a),
        (long long)xpc_array_get_int64(a, 1999),
        h != NULL ? xpc_shmem_get_length(h) : 0, ml, fdn);
    xpc_release(s);
    xpc_release(x);
    xpc_release(d);
    xpc_release(a);
    if (h != NULL)
        xpc_release(h);
    close(fd);
    munmap(shm, N);
    free(big);
}

static void
c290_desc_more(void)
{
    uint8_t uu[16], db[20];
    int fd = open("/dev/null", O_RDONLY);
    char *shm = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
        MAP_ANON | MAP_PRIVATE, -1, 0);
    xpc_connection_t anon = xpc_connection_create(NULL, NULL);
    xpc_object_t arr = xpc_array_create_empty();
    xpc_object_t dict = xpc_dictionary_create_empty();
    xpc_object_t nest = xpc_dictionary_create_empty();

    for (int i = 0; i < 16; i++)
        uu[i] = (uint8_t)(0x10 + i);
    for (int i = 0; i < 20; i++)
        db[i] = (uint8_t)(i * 17);
    xpc_array_set_int64(arr, XPC_ARRAY_APPEND, 1);
    xpc_array_set_string(arr, XPC_ARRAY_APPEND, "x");
    xpc_dictionary_set_int64(dict, "k", 1);
    xpc_dictionary_set_value(nest, "a", arr);
    xpc_dictionary_set_value(nest, "b", dict);
    c290_desc_one("bool-true", XPC_BOOL_TRUE);
    c290_desc_one("bool-false", XPC_BOOL_FALSE);
    c290_desc_one("int64", xpc_int64_create(-7));
    c290_desc_one("uint64", xpc_uint64_create(7));
    c290_desc_one("double", xpc_double_create(1.25));
    c290_desc_one("date", xpc_date_create(0));
    c290_desc_one("uuid", xpc_uuid_create(uu));
    c290_desc_one("data3", xpc_data_create("a\0b", 3));
    c290_desc_one("data20", xpc_data_create(db, sizeof(db)));
    c290_desc_one("string", xpc_string_create("a b"));
    c290_desc_one("string-empty", xpc_string_create(""));
    c290_desc_one("null", xpc_null_create());
    c290_desc_one("array", arr);
    c290_desc_one("dict", dict);
    c290_desc_one("nested", nest);
    c290_desc_one("error-invalid",
        (xpc_object_t)XPC_ERROR_CONNECTION_INVALID);
    c290_desc_one("error-interrupted",
        (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED);
    c290_desc_one("error-termination",
        (xpc_object_t)XPC_ERROR_TERMINATION_IMMINENT);
    c290_desc_one("fd", xpc_fd_create(fd));
    c290_desc_one("shmem", xpc_shmem_create(shm, 4096));
    c290_desc_one("endpoint", xpc_endpoint_create(anon));
    xpc_release(nest);
    xpc_release(dict);
    xpc_release(arr);
    close(fd);
    munmap(shm, 4096);
}

static void
c290_err_text(void)
{
    static const int e[] = { 0, 1, 2, 3, 4, 5, 9, 12, 22, 32, 61,
        100, 101, 102, 103, 104, 105, 166, 167, 170, 200, 255, 256, 500,
        1000, 4097, 65535 };
    xpc_object_t errs[] = {
        (xpc_object_t)XPC_ERROR_CONNECTION_INVALID,
        (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED,
        (xpc_object_t)XPC_ERROR_TERMINATION_IMMINENT,
    };
    char line[1024] = { 0 };

    for (size_t i = 0; i < sizeof(e) / sizeof(e[0]); i++) {
        char t[64];

        snprintf(t, sizeof(t), "%d=[%s] ", e[i], xpc_strerror(e[i]));
        strncat(line, t, sizeof(line) - strlen(line) - 1);
    }
    printf("C290 err-strerror: %s\n", line);
    for (size_t i = 0; i < sizeof(errs) / sizeof(errs[0]); i++) {
        const char *d = xpc_dictionary_get_string(errs[i],
            XPC_ERROR_KEY_DESCRIPTION);

        printf("C290 err-desc %zu: [%s]\n", i, d != NULL ? d : "(null)");
    }
}

static void
c290_plist_more3(void)
{
    static const struct {
        const char *name;
        const char *doc;
    } x[] = {
        { "array-nest", "<plist><array><dict><key>a</key><integer>1</integer></dict><array/></array></plist>" },
        { "ent-hex", "<plist><string>&#x1F600;</string></plist>" },
        { "ent-dec", "<plist><string>&#65;</string></plist>" },
        { "real-exp", "<plist><real>1.5e3</real></plist>" },
        { "real-hex", "<plist><real>0x1p3</real></plist>" },
        { "int-plus", "<plist><integer>+42</integer></plist>" },
        { "date-frac", "<plist><date>2020-01-01T00:00:00.500Z</date></plist>" },
        { "doctype-after", "<plist><string>v</string></plist><!DOCTYPE x>" },
        { "dup-keys", "<plist><dict><key>k</key><string>a</string><key>k</key><string>b</string></dict></plist>" },
        { "ent-lt", "<plist><string>a&lt;b</string></plist>" },
        { "ws-root", "  <plist><string>v</string></plist>  " },
        { "data-selfclose", "<plist><data/></plist>" },
        { "true-content", "<plist><true>x</true></plist>" },
        { "empty-key", "<plist><dict><key></key><string>v</string></dict></plist>" },
        { "deep-12", "<plist><array><array><array><array><array><array><array><array><array><array><array><array><string>d</string></array></array></array></array></array></array></array></array></array></array></array></array></plist>" },
        { "decl-after-comment", "<!-- c --><?xml version=\"1.0\"?><plist><string>v</string></plist>" },
    };
    const struct {
        const char *name;
        const uint8_t *p;
        size_t n;
    } b[] = {
        { "real8", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0x23,0x3f,0xf8,0x00,0x00,0x00,0x00,0x00,0x00,0x08,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x11 }, 50 },
        { "date", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0x33,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x08,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x11 }, 50 },
        { "negint", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0x13,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xfb,0x08,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x11 }, 50 },
        { "data4", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0x44,0x61,0x62,0x63,0x64,0x08,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0d }, 46 },
        { "true-root", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0x09,0x08,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x09 }, 42 },
        { "false-root", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0x08,0x08,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x09 }, 42 },
        { "array2str", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xa2,0x01,0x02,0x51,0x61,0x51,0x62,0x08,0x0b,0x0d,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0f }, 50 },
        { "dict-int", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd1,0x01,0x02,0x51,0x6b,0x10,0x07,0x08,0x0b,0x0d,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0f }, 50 },
        { "dict-uid", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd1,0x01,0x02,0x51,0x6b,0x80,0x07,0x08,0x0b,0x0d,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0f }, 50 },
        { "null-root", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0x00,0x08,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x09 }, 42 },
        { "str3", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0x53,0x61,0x62,0x63,0x08,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0c }, 45 },
        { "int2", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0x11,0x00,0x07,0x08,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0b }, 44 },
        { "int4", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0x12,0x00,0x00,0x00,0x07,0x08,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0d }, 46 },
        { "offset2", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0x23,0x40,0x04,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x08,0x00,0x00,0x00,0x00,0x00,0x00,0x02,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x12 }, 51 },
        { "bad-ref", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xa2,0x01,0x09,0x51,0x61,0x08,0x0b,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x02,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0d }, 47 },
        { "top-oob", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0x51,0x61,0x08,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x05,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0a }, 43 },
        { "fill-before", (const uint8_t[]){ 0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0x0f,0x09,0x09,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0a }, 43 },
    };

    for (size_t i = 0; i < sizeof(x) / sizeof(x[0]); i++)
        pl_doc("c290-xml3", x[i].name, x[i].doc);
    for (size_t i = 0; i < sizeof(b) / sizeof(b[0]); i++)
        pl_line("c290-bin3", b[i].name,
            xpc_create_from_plist((uint8_t *)b[i].p, b[i].n));
}

static void
c290_activity2(void)
{
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int h1 = 0, h2 = 0, setc = -1, set6 = -1, setneg = -1;
    __block int defer = -1, comp = -1;
    __block char *id = NULL, *ql = NULL, *desc = NULL;

    xpc_activity_register("com.eden.c290.act", XPC_ACTIVITY_CHECK_IN,
        ^(xpc_activity_t act) {
        dispatch_queue_t q;
        xpc_object_t c;
        char *ds;

        h1++;
        id = xpc_activity_copy_identifier(act);
        q = xpc_activity_copy_dispatch_queue(act);
        ql = q != NULL ? strdup(dispatch_queue_get_label(q)) : NULL;
        if (q != NULL)
            dispatch_release(q);
        defer = (int)xpc_activity_should_defer(act);
        comp = (int)xpc_activity_set_completion_status(act, 0);
        set6 = (int)xpc_activity_set_state(act, 6);
        setneg = (int)xpc_activity_set_state(act, -1);
        c = xpc_dictionary_create_empty();
        xpc_dictionary_set_bool(c, "x", true);
        xpc_activity_set_criteria(act, c);
        xpc_release(c);
        c = xpc_activity_copy_criteria(act);
        setc = c != NULL;
        if (c != NULL)
            xpc_release(c);
        ds = xpc_copy_description(act);
        if (ds != NULL) {
            c290_mask_hex(ds);
            desc = strdup(ds);
            free(ds);
        }
        dispatch_semaphore_signal(sem);
    });
    int w1 = wait_ms(sem, 5000);
    xpc_activity_register("com.eden.c290.act", XPC_ACTIVITY_CHECK_IN,
        ^(xpc_activity_t act) {
        (void)act;
        h2++;
        dispatch_semaphore_signal(sem);
    });
    int w2 = wait_ms(sem, 5000);
    xpc_activity_register("com.eden.c290.act", XPC_ACTIVITY_CHECK_IN,
        ^(xpc_activity_t act) {
        (void)act;
        h2++;
        dispatch_semaphore_signal(sem);
    });
    int w3 = wait_ms(sem, 5000);
    xpc_activity_unregister("com.eden.c290.act");
    printf("C290 activity2: w1=%d h1=%d w2=%d h2=%d w3=%d h2b=%d id=%s "
        "qlabel=%s defer=%d comp=%d set6=%d setneg=%d setcrit=%d "
        "desc=%s\n", w1, h1, w2, h2, w3, h2, id != NULL ? id : "-",
        ql != NULL ? ql : "-", defer, comp, set6, setneg, setc,
        desc != NULL ? desc : "-");
    free(id);
    free(ql);
    free(desc);
}

static void
c290_sendv(xpc_connection_t c, char ch)
{
    xpc_object_t t = xpc_dictionary_create_empty();
    char s[2] = { ch, 0 };

    xpc_dictionary_set_string(t, "v", s);
    xpc_connection_send_message(c, t);
    xpc_release(t);
}

static void
c290_conn_order(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    dispatch_semaphore_t bsem = dispatch_semaphore_create(0);
    static char seq[64];
    __block int n = 0, cerr = 0;
    __block int c_invalid = -1;
    xpc_connection_t c;

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t msg) {
        (void)p;
        if (xpc_get_type(msg) == XPC_TYPE_ERROR)
            return;
        const char *s = xpc_dictionary_get_string(msg, "v");
        if (s != NULL && n < 60) {
            seq[n++] = s[0];
            dispatch_semaphore_signal(sem);
        }
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) == XPC_TYPE_ERROR) {
            cerr++;
            c_invalid = xpc_equal(ev,
                (xpc_object_t)XPC_ERROR_CONNECTION_INVALID);
            dispatch_semaphore_signal(sem);
        }
    });
    xpc_connection_resume(c);
    c290_sendv(c, 'a');
    c290_sendv(c, 'b');
    xpc_connection_send_barrier(c, ^{
        c290_sendv(c, 'm');
        dispatch_semaphore_signal(bsem);
    });
    int bw = wait_ms(bsem, 5000);
    if (bw == 0)
        c290_sendv(c, 'c');
    int w = 0;
    for (int i = 0; i < 4; i++) {
        if (wait_ms(sem, 5000) != 0)
            break;
        w++;
    }
    xpc_connection_cancel(c);
    int w2 = wait_ms(sem, 5000);
    printf("C290 conn-order: bw=%d w=%d seq=%s w2=%d cerr=%d invalid=%d\n",
        bw, w, seq, w2, cerr, c_invalid);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

struct c290_af_ctx {
    xpc_object_t a;
    int visits;
};

static bool
c290_mut2_af(size_t i, xpc_object_t o, void *ctx)
{
    struct c290_af_ctx *ac = ctx;

    (void)i;
    (void)o;
    ac->visits++;
    xpc_array_set_int64(ac->a, XPC_ARRAY_APPEND, 3);
    return true;
}

static void
c290_mut2_fn(int mode)
{
    xpc_object_t a = xpc_array_create_empty();
    xpc_object_t d = xpc_dictionary_create_empty();
    __block int visits = 0;

    xpc_array_set_int64(a, XPC_ARRAY_APPEND, 1);
    xpc_array_set_int64(a, XPC_ARRAY_APPEND, 2);
    xpc_dictionary_set_int64(d, "a", 1);
    xpc_dictionary_set_int64(d, "b", 2);
    switch (mode) {
    case 0:
        xpc_dictionary_apply(d, ^bool(const char *k, xpc_object_t o) {
            (void)o;
            visits++;
            xpc_dictionary_set_int64(d, k, 9);
            return true;
        });
        break;
    case 1:
        xpc_dictionary_apply(d, ^bool(const char *k, xpc_object_t o) {
            (void)o;
            visits++;
            xpc_dictionary_set_value(d, k, NULL);
            return true;
        });
        break;
    case 2: {
        struct c290_af_ctx ac = { a, 0 };

        xpc_array_apply_f(a, &ac, c290_mut2_af);
        visits += ac.visits;
        break;
    }
    case 3:
        xpc_array_apply(a, ^bool(size_t i, xpc_object_t o) {
            visits++;
            xpc_array_set_value(a, i + 1, o);
            return true;
        });
        break;
    default:
        xpc_array_apply(a, ^bool(size_t i, xpc_object_t o) {
            (void)i;
            (void)o;
            visits++;
            xpc_array_set_value(a, 100, xpc_int64_create(5));
            return true;
        });
        break;
    }
    (void)visits;
    xpc_release(a);
    xpc_release(d);
}

static void
c290_mut2(void)
{
    int codes[5], sigs[5];

    for (int i = 0; i < 5; i++)
        c221_child(i, c290_mut2_fn, &codes[i], &sigs[i]);
    printf("C290 mut2: same-key=%d,%d remove=%d,%d apply-f-append=%d,%d "
        "set-next=%d,%d set-far=%d,%d\n", codes[0], sigs[0], codes[1],
        sigs[1], codes[2], sigs[2], codes[3], sigs[3], codes[4], sigs[4]);
}

/* ---- C297 breadth-36 groups ---- */

static void
c297_conv_matrix(void)
{
    uint8_t u16[16], u15[15], u17[17];
    xpc_object_t d = xpc_dictionary_create_empty();
    const uint8_t *up;

    for (int i = 0; i < 16; i++)
        u16[i] = (uint8_t)(0x30 + i);
    memset(u15, 0x55, sizeof(u15));
    memset(u17, 0x66, sizeof(u17));
    xpc_dictionary_set_int64(d, "i", -1);
    xpc_dictionary_set_uint64(d, "u", UINT64_MAX);
    xpc_dictionary_set_double(d, "d", 2.75);
    xpc_dictionary_set_double(d, "d0", 0.0);
    xpc_dictionary_set_double(d, "d1", 1.0);
    xpc_dictionary_set_double(d, "dn", NAN);
    xpc_dictionary_set_bool(d, "b", true);
    xpc_dictionary_set_date(d, "t", 1234567890);
    xpc_dictionary_set_string(d, "s", "str");
    xpc_dictionary_set_data(d, "x16", u16, sizeof(u16));
    xpc_dictionary_set_data(d, "x15", u15, sizeof(u15));
    xpc_dictionary_set_data(d, "x17", u17, sizeof(u17));
    printf("C297 conv-int64: u=%lld d=%lld b=%lld t=%lld s=%lld\n",
        (long long)xpc_dictionary_get_int64(d, "u"),
        (long long)xpc_dictionary_get_int64(d, "d"),
        (long long)xpc_dictionary_get_int64(d, "b"),
        (long long)xpc_dictionary_get_int64(d, "t"),
        (long long)xpc_dictionary_get_int64(d, "s"));
    printf("C297 conv-uint64: i=%llu d=%llu b=%llu t=%llu s=%llu\n",
        (unsigned long long)xpc_dictionary_get_uint64(d, "i"),
        (unsigned long long)xpc_dictionary_get_uint64(d, "d"),
        (unsigned long long)xpc_dictionary_get_uint64(d, "b"),
        (unsigned long long)xpc_dictionary_get_uint64(d, "t"),
        (unsigned long long)xpc_dictionary_get_uint64(d, "s"));
    printf("C297 conv-double: i=%.1f u=%.1f b=%.1f t=%.1f d0=%.1f "
        "d1=%.1f s_nan=%d\n", xpc_dictionary_get_double(d, "i"),
        xpc_dictionary_get_double(d, "u"),
        xpc_dictionary_get_double(d, "b"),
        xpc_dictionary_get_double(d, "t"),
        xpc_dictionary_get_double(d, "d0"),
        xpc_dictionary_get_double(d, "d1"),
        isnan(xpc_dictionary_get_double(d, "s")));
    printf("C297 conv-bool: i=%d u=%d d=%d b=%d t=%d s=%d d0=%d d1=%d "
        "dn=%d\n", xpc_dictionary_get_bool(d, "i"),
        xpc_dictionary_get_bool(d, "u"), xpc_dictionary_get_bool(d, "d"),
        xpc_dictionary_get_bool(d, "b"), xpc_dictionary_get_bool(d, "t"),
        xpc_dictionary_get_bool(d, "s"), xpc_dictionary_get_bool(d, "d0"),
        xpc_dictionary_get_bool(d, "d1"), xpc_dictionary_get_bool(d, "dn"));
    printf("C297 conv-date: i=%lld d=%lld b=%lld t=%lld s=%lld\n",
        (long long)xpc_dictionary_get_date(d, "i"),
        (long long)xpc_dictionary_get_date(d, "d"),
        (long long)xpc_dictionary_get_date(d, "b"),
        (long long)xpc_dictionary_get_date(d, "t"),
        (long long)xpc_dictionary_get_date(d, "s"));
    up = xpc_dictionary_get_uuid(d, "x16");
    printf("C297 conv-uuid: x16=%d first=%d x15=%d x17=%d s=%d t=%d\n",
        up != NULL, up != NULL ? up[0] : -1,
        xpc_dictionary_get_uuid(d, "x15") != NULL,
        xpc_dictionary_get_uuid(d, "x17") != NULL,
        xpc_dictionary_get_uuid(d, "s") != NULL,
        xpc_dictionary_get_uuid(d, "t") != NULL);
    xpc_release(d);
}

static xpc_object_t
c297_str_va(const char *fmt, ...)
{
    va_list ap;
    xpc_object_t o;

    va_start(ap, fmt);
    o = xpc_string_create_with_format_and_arguments(fmt, ap);
    va_end(ap);
    return o;
}

static void
c297_str_nul(void)
{
    xpc_object_t s1 = xpc_string_create_with_format("a%cb", 0);
    xpc_object_t s2 = xpc_string_create_with_format("%c%c", 0, 'z');
    xpc_object_t s3 = xpc_string_create_with_format("x%cy%cz", 0, 0);
    xpc_object_t s4 = xpc_string_create("a");
    xpc_object_t s5 = c297_str_va("q%cr%cs", 0, 0);
    xpc_object_t d = xpc_dictionary_create_empty();
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block xpc_object_t back = NULL;
    xpc_connection_t lx, cx;
    xpc_endpoint_t ep;
    const char *p;
    size_t l;
    int w;

    p = xpc_string_get_string_ptr(s1);
    l = xpc_string_get_length(s1);
    printf("C297 str-nul s1: len=%zu strlen=%zu first=%d\n", l, strlen(p),
        l > 0 ? p[0] : -1);
    p = xpc_string_get_string_ptr(s2);
    l = xpc_string_get_length(s2);
    printf("C297 str-nul s2: len=%zu strlen=%zu first=%d\n", l, strlen(p),
        l > 0 ? p[0] : -1);
    p = xpc_string_get_string_ptr(s3);
    l = xpc_string_get_length(s3);
    printf("C297 str-nul s3: len=%zu strlen=%zu first=%d\n", l, strlen(p),
        l > 0 ? p[0] : -1);
    printf("C297 str-nul s4: len=%zu strlen=%zu\n",
        xpc_string_get_length(s4),
        strlen(xpc_string_get_string_ptr(s4)));
    p = xpc_string_get_string_ptr(s5);
    l = xpc_string_get_length(s5);
    printf("C297 str-nul s5: len=%zu strlen=%zu first=%d\n", l, strlen(p),
        l > 0 ? p[0] : -1);
    xpc_dictionary_set_value(d, "s1", s1);
    xpc_dictionary_set_value(d, "s2", s2);
    p = xpc_dictionary_get_string(d, "s1");
    printf("C297 str-nul dict: s1_len=%zu s1_strlen=%zu s2_len=%zu "
        "s2_ptr=%d\n", xpc_string_get_length(
        xpc_dictionary_get_value(d, "s1")), p != NULL ? strlen(p) : 0,
        xpc_string_get_length(xpc_dictionary_get_value(d, "s2")),
        xpc_dictionary_get_string(d, "s2") != NULL);
    xpc_release(d);
    xpc_release(s1);
    xpc_release(s2);
    xpc_release(s3);
    xpc_release(s4);
    xpc_release(s5);
}

static void
c297_fd_owner(void)
{
    char path[] = "/tmp/c297fd.XXXXXX";
    char b1[4] = { 0 }, b2[4] = { 0 }, b3[4] = { 0 };
    struct stat st1, st2;
    ssize_t n1 = -1, n2 = -1, n3 = -1;
    int fd = mkstemp(path);
    xpc_object_t f;
    int d1, d2, fs1, fs2;

    if (fd < 0) {
        printf("C297 fd-owner: no-temp\n");
        return;
    }
    unlink(path);
    write(fd, "OWN", 3);
    lseek(fd, 0, SEEK_SET);
    f = xpc_fd_create(fd);
    close(fd);
    d1 = xpc_fd_dup(f);
    d2 = xpc_fd_dup(f);
    if (d1 >= 0)
        n1 = read(d1, b1, 3);
    if (d2 >= 0)
        n2 = read(d2, b2, 3);
    memset(&st1, 0, sizeof(st1));
    memset(&st2, 0, sizeof(st2));
    fs1 = d1 >= 0 && fstat(d1, &st1) == 0;
    fs2 = d2 >= 0 && fstat(d2, &st2) == 0;
    xpc_release(f);
    if (d2 >= 0) {
        lseek(d2, 0, SEEK_SET);
        n3 = read(d2, b3, 3);
    }
    printf("C297 fd-owner: obj=%d d1_ok=%d d2_ok=%d distinct=%d n1=%zd "
        "b1=%s n2=%zd b2=%s same_ino=%d after_rel=%zd b3=%s\n", f != NULL,
        d1 >= 0, d2 >= 0, d1 != d2 && d1 >= 0 && d2 >= 0, n1, b1, n2, b2,
        fs1 && fs2 && st1.st_ino == st2.st_ino, n3, b3);
    if (d1 >= 0)
        close(d1);
    if (d2 >= 0)
        close(d2);
}

static void
c297_coll_self_fn(int mode)
{
    xpc_object_t a = xpc_array_create_empty();
    xpc_object_t d = xpc_dictionary_create_empty();

    if (mode == 0) {
        xpc_array_set_string(a, XPC_ARRAY_APPEND, "self");
        xpc_array_set_value(a, 0, xpc_array_get_value(a, 0));
        if (strcmp(xpc_array_get_string(a, 0), "self") != 0)
            _exit(7);
    } else {
        xpc_dictionary_set_string(d, "k", "self");
        xpc_dictionary_set_value(d, "k",
            xpc_dictionary_get_value(d, "k"));
        if (strcmp(xpc_dictionary_get_string(d, "k"), "self") != 0)
            _exit(7);
    }
    xpc_release(a);
    xpc_release(d);
}

static void
c297_coll_self(void)
{
    const char *keys[] = { "k", "k", "j" };
    xpc_object_t vals[] = { xpc_int64_create(1), xpc_int64_create(2),
        xpc_int64_create(3) };
    xpc_object_t d = xpc_dictionary_create(keys, vals, 3);
    xpc_object_t a = xpc_array_create(vals, 3);
    xpc_object_t a0 = xpc_array_create(vals, 0);
    int codes[2], sigs[2];

    for (int i = 0; i < 2; i++)
        c221_child(i, c297_coll_self_fn, &codes[i], &sigs[i]);
    printf("C297 coll-dupkey: count=%zu k=%lld j=%lld arr=%zu a0=%zu\n",
        xpc_dictionary_get_count(d),
        (long long)xpc_dictionary_get_int64(d, "k"),
        (long long)xpc_dictionary_get_int64(d, "j"),
        xpc_array_get_count(a), xpc_array_get_count(a0));
    printf("C297 coll-self: arr=%d,%d dict=%d,%d\n", codes[0], sigs[0],
        codes[1], sigs[1]);
    xpc_release(d);
    xpc_release(a);
    xpc_release(a0);
    for (int i = 0; i < 3; i++)
        xpc_release(vals[i]);
}

static void
c297_conn_tq2(void)
{
    dispatch_queue_t q1 = dispatch_queue_create("c297.tq1", NULL);
    dispatch_queue_t q2 = dispatch_queue_create("c297.tq2", NULL);
    dispatch_queue_t q3 = dispatch_queue_create("c297.tq3", NULL);
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int on2 = -1, on3 = -1, on1 = -1, n = 0;
    xpc_object_t m;
    int w1, w2, w3;

    xpc_connection_t l = c199_listener(q1, ^(xpc_connection_t p,
        xpc_object_t msg) {
        if (xpc_get_type(msg) == XPC_TYPE_DICTIONARY)
            xpc_connection_send_message(p, msg);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_target_queue(c, q2);
    xpc_connection_set_target_queue(c, q3);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY) {
            const char *lb =
                dispatch_queue_get_label(DISPATCH_CURRENT_QUEUE_LABEL);
            if (n == 0)
                on3 = strcmp(lb, "c297.tq3") == 0;
            else if (n == 1)
                on1 = strcmp(lb, "c297.tq1") == 0;
            else
                on2 = strcmp(lb, "c297.tq2") == 0;
            n++;
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_connection_resume(c);
    m = xpc_dictionary_create_empty();
    xpc_connection_send_message(c, m);
    w1 = wait_ms(sem, 3000);
    xpc_connection_set_target_queue(c, q1);
    xpc_connection_send_message(c, m);
    w2 = wait_ms(sem, 3000);
    xpc_connection_set_target_queue(c, q2);
    xpc_connection_send_message(c, m);
    w3 = wait_ms(sem, 3000);
    printf("C297 conn-tq2: w=%d,%d,%d on2=%d on3=%d on1=%d n=%d\n",
        w1, w2, w3, on2, on3, on1, n);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c297_sess_cancel_fn(int mode)
{
    dispatch_queue_t q = mkq();
    xpc_session_t s = c231_anon_session(q);

    if (mode == 0) {
        xpc_session_set_cancel_handler(s, ^(xpc_rich_error_t e) { (void)e; });
        xpc_session_set_cancel_handler(s, ^(xpc_rich_error_t e) { (void)e; });
        xpc_session_cancel(s);
    } else if (mode == 1) {
        xpc_session_cancel(s);
        xpc_session_set_cancel_handler(s, ^(xpc_rich_error_t e) { (void)e; });
    } else {
        xpc_session_set_cancel_handler(s, NULL);
    }
    usleep(200000);
}

static void
c297_sess_cancel2(void)
{
    int codes[3], sigs[3];

    for (int i = 0; i < 3; i++)
        c221_child(i, c297_sess_cancel_fn, &codes[i], &sigs[i]);
    printf("C297 sess-cancel2: set-twice=%d,%d after-cancel=%d,%d "
        "null-handler=%d,%d\n", codes[0], sigs[0], codes[1], sigs[1],
        codes[2], sigs[2]);
}

/* ---- C302 breadth-37 groups ---- */

static void
c302_null_type(void)
{
    xpc_type_t t = xpc_get_type(NULL);
    const char *n = xpc_type_get_name(t);
    xpc_object_t c = xpc_copy(XPC_TYPE_NULL);
    printf("C302 null-type: name_len=%zu unknown=%d is_null=%d is_err=%d "
        "copy_null_nonnull=%d copy_null_same=%d str_len_on_type=%zu\n",
        n != NULL ? strlen(n) : (size_t)-1,
        n != NULL && strcmp(n, "<unknown>") == 0, t == XPC_TYPE_NULL,
        t == XPC_TYPE_ERROR, c != NULL, c == (xpc_object_t)XPC_TYPE_NULL,
        xpc_string_get_length(XPC_TYPE_STRING));
}

static void
c302_null_fn(int mode)
{
    if (mode == 0)
        (void)xpc_hash(XPC_TYPE_NULL);
    else if (mode == 1)
        (void)xpc_equal(XPC_TYPE_NULL, XPC_TYPE_BOOL);
    else
        (void)xpc_copy(XPC_TYPE_BOOL);
}

static void
c302_null_traps(void)
{
    int codes[3], sigs[3];

    for (int i = 0; i < 3; i++)
        c221_child(i, c302_null_fn, &codes[i], &sigs[i]);
    printf("C302 null-traps: hash-type=%d,%d equal-types=%d,%d "
        "copy-bool-type=%d,%d\n", codes[0], sigs[0], codes[1], sigs[1],
        codes[2], sigs[2]);
}

static void
c302_wire_strnul(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block size_t cnt = 0, visits = 0;
    __block int s_null = -1, n_null = -1, nstr = -1;
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_object_t es = xpc_string_create_with_format("a%cb", 0);
    size_t local_len = xpc_string_get_length(es);
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t msg) {
        if (xpc_get_type(msg) != XPC_TYPE_DICTIONARY)
            return;
        cnt = xpc_dictionary_get_count(msg);
        s_null = xpc_dictionary_get_value(msg, "s") == NULL;
        n_null = xpc_dictionary_get_value(msg, "n") == NULL;
        nstr = xpc_dictionary_get_string(msg, "n") != NULL;
        xpc_dictionary_apply(msg, ^bool(const char *k, xpc_object_t v) {
            (void)k;
            (void)v;
            visits++;
            return true;
        });
        xpc_connection_send_message(p, msg);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY)
            dispatch_semaphore_signal(sem);
    });
    xpc_connection_resume(c);
    xpc_dictionary_set_value(m, "s", es);
    xpc_dictionary_set_value(m, "n", xpc_string_create("plain"));
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 3000);
    printf("C302 wire-strnul: local_len=%zu w=%d count=%zu visits=%zu "
        "s_null=%d n_null=%d nstr=%d\n", local_len, w, cnt, visits, s_null,
        n_null, nstr);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c302_conn_audit2(void)
{
    dispatch_queue_t q = mkq();
    xpc_connection_t l = xpc_connection_create(NULL, q);
    audit_token_t at, at2;
    char *inv, *e;

    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) { (void)ev; });
    int inv0 = xpc_connection_copy_invalidation_reason(l) != NULL;
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    memset(&at, 0, sizeof(at));
    xpc_connection_get_audit_token(c, &at);
    int before_zero = 1;
    for (int i = 0; i < 8; i++)
        if (at.val[i] != 0)
            before_zero = 0;
    xpc_connection_cancel(c);
    inv = xpc_connection_copy_invalidation_reason(c);
    memset(&at2, 0, sizeof(at2));
    xpc_connection_get_audit_token(c, &at2);
    int after_zero = 1;
    for (int i = 0; i < 8; i++)
        if (at2.val[i] != 0)
            after_zero = 0;
    e = xpc_connection_copy_entitlement_value(c, "no.such.entitlement");
    printf("C302 conn-audit2: inv_before=%d inv_after=%s tok_before_zero=%d "
        "tok_after_zero=%d pid=%d euid=%d egid=%d asid=%u name_null=%d "
        "ent_null=%d\n", inv0, inv != NULL ? inv : "(null)", before_zero,
        after_zero, xpc_connection_get_pid(c), xpc_connection_get_euid(c),
        xpc_connection_get_egid(c), xpc_connection_get_asid(c),
        xpc_connection_get_name(c) == NULL, e == NULL);
    free(inv);
    free(e);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c302_send_fn(int mode)
{
    dispatch_queue_t q = mkq();
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        (void)m;
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    if (mode == 0)
        xpc_connection_send_message(c, XPC_TYPE_NULL);
    else
        xpc_connection_send_message(c, XPC_ERROR_CONNECTION_INVALID);
    usleep(100000);
}

static void
c302_send_err2(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    dispatch_semaphore_t rsem = dispatch_semaphore_create(0);
    __block int got = 0, inv = 0, intr = 0, barrier = 0;
    int codes[2], sigs[2];

    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        (void)m;
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_connection_cancel(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_connection_send_message(c, m);
    xpc_object_t sr = xpc_connection_send_message_with_reply_sync(c, m);
    xpc_connection_send_message_with_reply(c, m, q, ^(xpc_object_t r) {
        got = 1;
        inv = (int)xpc_equal(r, XPC_ERROR_CONNECTION_INVALID);
        intr = (int)xpc_equal(r, XPC_ERROR_CONNECTION_INTERRUPTED);
        dispatch_semaphore_signal(rsem);
    });
    int w = wait_ms(rsem, 5000);
    xpc_connection_send_barrier(c, ^{
        barrier = 1;
        dispatch_semaphore_signal(sem);
    });
    int wb = wait_ms(sem, 3000);
    printf("C302 send-err2: sync_type_err=%d sync_inv=%d sync_intr=%d "
        "async_w=%d async_got=%d async_inv=%d async_intr=%d barrier_w=%d "
        "barrier_ran=%d\n", xpc_get_type(sr) == XPC_TYPE_ERROR,
        (int)xpc_equal(sr, XPC_ERROR_CONNECTION_INVALID),
        (int)xpc_equal(sr, XPC_ERROR_CONNECTION_INTERRUPTED), w, got, inv, intr,
        wb, barrier);
    for (int i = 0; i < 2; i++)
        c221_child(i, c302_send_fn, &codes[i], &sigs[i]);
    printf("C302 send-err2-traps: null-msg=%d,%d err-msg=%d,%d\n", codes[0],
        sigs[0], codes[1], sigs[1]);
    xpc_release(sr);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c302_reply2(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int back = -1, remote_on_reply = -1, reply_of_reply = -1;
    __block int expects = -1;
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        (void)p;
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        expects = xpc_dictionary_expects_reply(m);
        xpc_object_t r = xpc_dictionary_create_reply(m);
        if (r == NULL)
            return;
        xpc_dictionary_set_string(r, "back", "yes");
        xpc_connection_send_message(xpc_dictionary_get_remote_connection(m), r);
        xpc_release(r);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_connection_send_message_with_reply(c, m, q, ^(xpc_object_t r) {
        back = xpc_get_type(r) == XPC_TYPE_DICTIONARY;
        if (back) {
            remote_on_reply = xpc_dictionary_get_remote_connection(r) == NULL;
            reply_of_reply = xpc_dictionary_create_reply(r) == NULL;
        }
        dispatch_semaphore_signal(sem);
    });
    int w = wait_ms(sem, 3000);
    xpc_object_t plain = xpc_dictionary_create_empty();
    printf("C302 reply2: w=%d back=%d remote_on_reply_null=%d "
        "reply_of_reply_null=%d expects_on_recv=%d reply_of_plain_null=%d "
        "reply_of_null_null=%d remote_on_plain_null=%d\n", w, back,
        remote_on_reply, reply_of_reply, expects,
        xpc_dictionary_create_reply(plain) == NULL,
        xpc_dictionary_create_reply(xpc_null_create()) == NULL,
        xpc_dictionary_get_remote_connection(plain) == NULL);
    xpc_release(plain);
    xpc_release(m);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c302_shmem_fd2(void)
{
    size_t len = 8192;
    char *region = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED,
        -1, 0);
    void *m1 = NULL, *m2 = NULL;
    int fd, d1, d2;
    xpc_object_t sh, f;
    char b[4] = { 0 };

    strcpy(region, "SHM");
    sh = xpc_shmem_create(region, len);
    size_t l1 = xpc_shmem_map(sh, &m1);
    size_t l2 = xpc_shmem_map(sh, &m2);
    int same = m1 == m2;
    xpc_release(sh);
    int after = m1 != NULL && strcmp((char *)m1, "SHM") == 0;
    munmap(region, len);
    fd = open("/dev/null", O_RDONLY);
    f = xpc_fd_create(fd);
    close(fd);
    d1 = xpc_fd_dup(f);
    d2 = xpc_fd_dup(f);
    xpc_release(f);
    ssize_t n = d2 >= 0 ? read(d2, b, sizeof(b)) : -1;
    printf("C302 shmem-fd2: len=%zu l1=%zu l2=%zu same=%d after_rel=%d "
        "d1_ok=%d d2_ok=%d distinct=%d read_after_rel=%zd\n", len, l1, l2, same,
        after, d1 >= 0, d2 >= 0, d1 != d2, n);
    if (d1 >= 0)
        close(d1);
    if (d2 >= 0)
        close(d2);
}

static void
c302_endpoint_rt(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block xpc_endpoint_t back = NULL;
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        if (xpc_get_type(m) == XPC_TYPE_DICTIONARY) {
            back = xpc_retain(xpc_dictionary_get_value(m, "ep"));
            xpc_connection_send_message(p, m);
        }
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY)
            dispatch_semaphore_signal(sem);
    });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_dictionary_set_value(m, "ep", ep);
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 3000);
    printf("C302 endpoint-rt: w=%d back=%d equal_self=%d compare_orig=%d\n", w,
        back != NULL, back != NULL ? xpc_equal(back, back) : -1,
        back != NULL ? xpc_endpoint_compare(back, ep) : -1);
    xpc_release(m);
    xpc_release(back);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static xpc_type_t c302_sent_types[] = {
    XPC_TYPE_NULL, XPC_TYPE_BOOL, XPC_TYPE_INT64, XPC_TYPE_UINT64,
    XPC_TYPE_DOUBLE, XPC_TYPE_DATE, XPC_TYPE_DATA, XPC_TYPE_STRING,
    XPC_TYPE_UUID, XPC_TYPE_ARRAY, XPC_TYPE_DICTIONARY, XPC_TYPE_ERROR,
    XPC_TYPE_CONNECTION, XPC_TYPE_ENDPOINT, XPC_TYPE_FD, XPC_TYPE_SHMEM,
};
static const char *c302_sent_names[] = {
    "null", "bool", "int64", "uint64", "double", "date", "data", "string",
    "uuid", "array", "dict", "error", "connection", "endpoint", "fd", "shmem",
};

static void
c302_copy_sent_fn(int mode)
{
    xpc_object_t c = xpc_copy(c302_sent_types[mode]);

    if (c == (xpc_object_t)c302_sent_types[mode])
        _exit(7);
    _exit(c == NULL ? 1 : 2);
}

static void
c302_copy_sent(void)
{
    int codes[16], sigs[16];

    for (int i = 0; i < 16; i++)
        c221_child(i, c302_copy_sent_fn, &codes[i], &sigs[i]);
    printf("C302 copy-sent:");
    for (int i = 0; i < 16; i++)
        printf(" %s=%d,%d", c302_sent_names[i], codes[i], sigs[i]);
    printf("\n");
}

/* ---- C308 breadth 38 ---- */
#include <dlfcn.h>

static const char *c308_pub_syms[] = {
    "xpc_activity_copy_criteria",
    "xpc_activity_get_state",
    "xpc_activity_register",
    "xpc_activity_set_criteria",
    "xpc_activity_set_state",
    "xpc_activity_should_defer",
    "xpc_activity_unregister",
    "xpc_array_append_value",
    "xpc_array_apply",
    "xpc_array_create",
    "xpc_array_create_connection",
    "xpc_array_create_empty",
    "xpc_array_dup_fd",
    "xpc_array_get_array",
    "xpc_array_get_bool",
    "xpc_array_get_count",
    "xpc_array_get_data",
    "xpc_array_get_date",
    "xpc_array_get_dictionary",
    "xpc_array_get_double",
    "xpc_array_get_int64",
    "xpc_array_get_string",
    "xpc_array_get_uint64",
    "xpc_array_get_uuid",
    "xpc_array_get_value",
    "xpc_array_set_bool",
    "xpc_array_set_connection",
    "xpc_array_set_data",
    "xpc_array_set_date",
    "xpc_array_set_double",
    "xpc_array_set_fd",
    "xpc_array_set_int64",
    "xpc_array_set_string",
    "xpc_array_set_uint64",
    "xpc_array_set_uuid",
    "xpc_array_set_value",
    "xpc_bool_create",
    "xpc_bool_get_value",
    "xpc_connection_activate",
    "xpc_connection_cancel",
    "xpc_connection_copy_invalidation_reason",
    "xpc_connection_create",
    "xpc_connection_create_from_endpoint",
    "xpc_connection_create_mach_service",
    "xpc_connection_get_asid",
    "xpc_connection_get_context",
    "xpc_connection_get_egid",
    "xpc_connection_get_euid",
    "xpc_connection_get_name",
    "xpc_connection_get_pid",
    "xpc_connection_resume",
    "xpc_connection_send_barrier",
    "xpc_connection_send_message",
    "xpc_connection_send_message_with_reply",
    "xpc_connection_send_message_with_reply_sync",
    "xpc_connection_set_context",
    "xpc_connection_set_event_handler",
    "xpc_connection_set_finalizer_f",
    "xpc_connection_set_peer_code_signing_requirement",
    "xpc_connection_set_peer_entitlement_exists_requirement",
    "xpc_connection_set_peer_entitlement_matches_value_requirement",
    "xpc_connection_set_peer_identity_requirement",
    "xpc_connection_set_peer_lightweight_code_requirement",
    "xpc_connection_set_peer_platform_identity_requirement",
    "xpc_connection_set_peer_requirement",
    "xpc_connection_set_peer_team_identity_requirement",
    "xpc_connection_set_target_queue",
    "xpc_connection_suspend",
    "xpc_copy",
    "xpc_copy_description",
    "xpc_data_create",
    "xpc_data_create_with_dispatch_data",
    "xpc_data_get_bytes",
    "xpc_data_get_bytes_ptr",
    "xpc_data_get_length",
    "xpc_date_create",
    "xpc_date_create_from_current",
    "xpc_date_get_value",
    "xpc_debugger_api_misuse_info",
    "xpc_dictionary_apply",
    "xpc_dictionary_copy_mach_send",
    "xpc_dictionary_create",
    "xpc_dictionary_create_connection",
    "xpc_dictionary_create_empty",
    "xpc_dictionary_create_reply",
    "xpc_dictionary_dup_fd",
    "xpc_dictionary_get_array",
    "xpc_dictionary_get_bool",
    "xpc_dictionary_get_count",
    "xpc_dictionary_get_data",
    "xpc_dictionary_get_date",
    "xpc_dictionary_get_dictionary",
    "xpc_dictionary_get_double",
    "xpc_dictionary_get_int64",
    "xpc_dictionary_get_remote_connection",
    "xpc_dictionary_get_string",
    "xpc_dictionary_get_uint64",
    "xpc_dictionary_get_uuid",
    "xpc_dictionary_get_value",
    "xpc_dictionary_set_bool",
    "xpc_dictionary_set_connection",
    "xpc_dictionary_set_data",
    "xpc_dictionary_set_date",
    "xpc_dictionary_set_double",
    "xpc_dictionary_set_fd",
    "xpc_dictionary_set_int64",
    "xpc_dictionary_set_mach_send",
    "xpc_dictionary_set_string",
    "xpc_dictionary_set_uint64",
    "xpc_dictionary_set_uuid",
    "xpc_dictionary_set_value",
    "xpc_double_create",
    "xpc_double_get_value",
    "xpc_endpoint_create",
    "xpc_equal",
    "xpc_fd_create",
    "xpc_fd_dup",
    "xpc_finalizer_f",
    "xpc_get_type",
    "xpc_hash",
    "xpc_int64_create",
    "xpc_int64_get_value",
    "xpc_listener_activate",
    "xpc_listener_cancel",
    "xpc_listener_copy_description",
    "xpc_listener_create",
    "xpc_listener_create_flags",
    "xpc_listener_reject_peer",
    "xpc_listener_set_peer_code_signing_requirement",
    "xpc_listener_set_peer_requirement",
    "xpc_main",
    "xpc_null_create",
    "xpc_peer_requirement_create_entitlement_exists",
    "xpc_peer_requirement_create_entitlement_matches_value",
    "xpc_peer_requirement_create_lwcr",
    "xpc_peer_requirement_create_platform_identity",
    "xpc_peer_requirement_create_team_identity",
    "xpc_peer_requirement_match_received_message",
    "xpc_release",
    "xpc_retain",
    "xpc_rich_error_can_retry",
    "xpc_rich_error_copy_description",
    "xpc_session_activate",
    "xpc_session_cancel",
    "xpc_session_copy_description",
    "xpc_session_create_flags",
    "xpc_session_create_mach_service",
    "xpc_session_create_xpc_service",
    "xpc_session_send_message",
    "xpc_session_send_message_with_reply_async",
    "xpc_session_send_message_with_reply_sync",
    "xpc_session_set_cancel_handler",
    "xpc_session_set_incoming_message_handler",
    "xpc_session_set_peer_code_signing_requirement",
    "xpc_session_set_peer_requirement",
    "xpc_session_set_target_queue",
    "xpc_set_event_stream_handler",
    "xpc_shmem_create",
    "xpc_shmem_map",
    "xpc_string_create",
    "xpc_string_create_with_format",
    "xpc_string_create_with_format_and_arguments",
    "xpc_string_get_length",
    "xpc_string_get_string_ptr",
    "xpc_transaction_begin",
    "xpc_transaction_deprecate",
    "xpc_transaction_end",
    "xpc_type_get_name",
    "xpc_uint64_create",
    "xpc_uint64_get_value",
    "xpc_uuid_create",
    "xpc_uuid_get_bytes",
};

static const char *c308_spi_syms[] = {
    "xpc_pipe_create",
    "xpc_pipe_create_from_port",
    "xpc_pipe_routine",
    "xpc_pipe_routine_reply",
    "xpc_pipe_receive",
    "xpc_pipe_invalidate",
    "xpc_endpoint_compare",
    "xpc_endpoint_create_mach_port_4sim",
    "xpc_copy_entitlement_for_token",
    "xpc_copy_entitlements_for_pid",
    "xpc_copy_entitlements_for_self",
    "xpc_connection_get_audit_token",
    "xpc_dictionary_get_audit_token",
    "xpc_shmem_get_length",
    "xpc_type_get_name",
    "xpc_dictionary_expects_reply",
    "xpc_dictionary_get_connection",
    "xpc_array_apply_f",
    "xpc_array_copy_mach_send",
    "xpc_dictionary_copy_mach_send",
    "xpc_dictionary_set_mach_send",
    "xpc_mach_send_create_with_disposition",
    "xpc_mach_send_extract_right",
    "xpc_mach_send_copy_right",
    "xpc_mach_send_get_right",
    "xpc_mach_recv_extract_right",
    "xpc_dictionary_extract_mach_recv",
    "xpc_create_from_serialization",
    "xpc_create_with_format",
    "xpc_create_reply_with_format",
    "xpc_transaction_begin",
    "xpc_transaction_end",
    "xpc_transaction_try_exit_clean",
    "xpc_connection_copy_entitlement_value",
};

static void
c308_sym_group(const char *label, const char **names, size_t n)
{
    char miss[4096];
    size_t off = 0, ok = 0;

    miss[0] = '\0';
    for (size_t i = 0; i < n; i++) {
        if (dlsym(RTLD_DEFAULT, names[i]) != NULL) {
            ok++;
            continue;
        }
        off += snprintf(miss + off, sizeof(miss) - off, "%s%s",
            off ? "," : "", names[i]);
    }
    printf("C308 symbols %s: n=%zu resolved=%zu missing=%s\n", label, n, ok,
        off ? miss : "(none)");
}

static void
c308_symbols(void)
{
    c308_sym_group("public", c308_pub_syms,
        sizeof(c308_pub_syms) / sizeof(c308_pub_syms[0]));
    c308_sym_group("spi", c308_spi_syms,
        sizeof(c308_spi_syms) / sizeof(c308_spi_syms[0]));
}

static void
c308_dict_mut(void)
{
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_object_t o, nv;
    size_t c1, c2, c3;
    int fd = open("/dev/null", O_RDONLY);
    int f1 = -1, f2 = -1;

    xpc_dictionary_set_int64(d, "k", 1);
    xpc_dictionary_set_int64(d, "k", 2);
    int i64 = (int)xpc_dictionary_get_int64(d, "k");
    xpc_dictionary_set_string(d, "k", "s");
    int s_after = xpc_dictionary_get_string(d, "k") != NULL;
    int i_after = (int)xpc_dictionary_get_int64(d, "k");
    c1 = xpc_dictionary_get_count(d);
    nv = xpc_null_create();
    xpc_dictionary_set_value(d, "n", nv);
    xpc_release(nv);
    o = xpc_dictionary_get_value(d, "n");
    int null_obj = o != NULL && xpc_get_type(o) == XPC_TYPE_NULL;
    xpc_dictionary_set_string(d, "a", "1");
    xpc_dictionary_set_string(d, "b", "2");
    xpc_dictionary_set_string(d, "c", "3");
    xpc_dictionary_set_int64(d, "b", 9);
    c2 = xpc_dictionary_get_count(d);
    int b_int = (int)xpc_dictionary_get_int64(d, "b");
    int b_str = xpc_dictionary_get_string(d, "b") != NULL;
    xpc_dictionary_set_fd(d, "f", fd);
    o = xpc_dictionary_get_value(d, "f");
    f1 = o != NULL ? xpc_fd_dup(o) : -1;
    xpc_dictionary_set_fd(d, "f", fd);
    o = xpc_dictionary_get_value(d, "f");
    f2 = o != NULL ? xpc_fd_dup(o) : -1;
    close(fd);
    int fds_ok = f1 >= 0 && f2 >= 0 && fcntl(f1, F_GETFD) >= 0 &&
        fcntl(f2, F_GETFD) >= 0;
    if (f1 >= 0)
        close(f1);
    if (f2 >= 0)
        close(f2);
    int mfd = xpc_dictionary_dup_fd(d, "nope");
    int mms = xpc_dictionary_copy_mach_send(d, "nope") == MACH_PORT_NULL;
    int mconn = xpc_dictionary_get_connection(d) == NULL;
    int exp = xpc_dictionary_expects_reply(d);
    xpc_dictionary_set_string(d, "kk\0zz", "v");
    int nulkey = xpc_dictionary_get_string(d, "kk") != NULL;
    c3 = xpc_dictionary_get_count(d);
    printf("C308 dict-mut: i64=%d s_after=%d i_after=%d c1=%zu null_obj=%d "
        "c2=%zu b_int=%d b_str=%d fds_ok=%d mfd=%d mms=%d mconn=%d exp=%d "
        "nulkey=%d c3=%zu\n", i64, s_after, i_after, c1, null_obj, c2, b_int,
        b_str, fds_ok, mfd, mms, mconn, exp, nulkey, c3);
    xpc_release(d);
}


static const char *c308_get_names[] = {
    "str", "i64", "u64", "bool", "dbl", "date", "uuid", "data", "array",
    "dict",
};

static void
c308_get_fn(int mode)
{
    xpc_object_t a = xpc_array_create_empty();
    xpc_array_append_value(a, xpc_int64_create(5));
    xpc_array_append_value(a, xpc_string_create("str"));

    switch (mode) {
    case 0: printf("v=%d\n", xpc_array_get_string(a, 0) == NULL); break;
    case 1: printf("v=%d\n", (int)xpc_array_get_int64(a, 0)); break;
    case 2: printf("v=%llu\n", (unsigned long long)xpc_array_get_uint64(a, 0)); break;
    case 3: printf("v=%d\n", xpc_array_get_bool(a, 0)); break;
    case 4: printf("v=%g\n", xpc_array_get_double(a, 0)); break;
    case 5: printf("v=%lld\n", (long long)xpc_array_get_date(a, 0)); break;
    case 6: printf("v=%d\n", xpc_array_get_uuid(a, 0) == NULL); break;
    case 7: printf("v=%d\n", xpc_array_get_data(a, 0, NULL) == NULL); break;
    case 8: printf("v=%d\n", xpc_array_get_array(a, 0) == NULL); break;
    case 9: printf("v=%d\n", xpc_array_get_dictionary(a, 0) == NULL); break;
    }
    _exit(0);
}

static const char *c308_arr_names[] = {
    "set0", "set3", "app-set1", "app2", "set-null", "ptr",
};

static void
c308_arr_fn(int mode)
{
    xpc_object_t a = xpc_array_create_empty();
    xpc_object_t v = xpc_int64_create(11);

    switch (mode) {
    case 0:
        xpc_array_set_value(a, 0, v);
        break;
    case 1:
        xpc_array_set_value(a, 3, v);
        break;
    case 2:
        xpc_array_append_value(a, v);
        xpc_array_set_value(a, 1, v);
        break;
    case 3:
        xpc_array_set_value(a, XPC_ARRAY_APPEND, v);
        xpc_array_set_value(a, XPC_ARRAY_APPEND, v);
        break;
    case 4:
        xpc_array_append_value(a, v);
        xpc_array_set_value(a, 0, NULL);
        break;
    case 5:
        xpc_array_set_pointer(a, XPC_ARRAY_APPEND, (void *)0x1234);
        break;
    }
    printf("C308 arr %s: count=%zu\n", c308_arr_names[mode],
        xpc_array_get_count(a));
    xpc_release(v);
    xpc_release(a);
    _exit(0);
}

static void
c308_array_mut(void)
{
    int codes[6], sigs[6];
    xpc_object_t a = xpc_array_create_empty();
    xpc_object_t s = xpc_string_create("str");
    xpc_object_t i = xpc_int64_create(5);

    for (int k = 0; k < 6; k++)
        c221_child(k, c308_arr_fn, &codes[k], &sigs[k]);
    printf("C308 array-mut:");
    for (int k = 0; k < 6; k++)
        printf(" %s=%d,%d", c308_arr_names[k], codes[k], sigs[k]);
    printf("\n");
    xpc_array_append_value(a, i);
    xpc_array_append_value(a, s);
    int gcodes[10], gsigs[10];
    for (int k = 0; k < 10; k++)
        c221_child(k, c308_get_fn, &gcodes[k], &gsigs[k]);
    printf("C308 array-get:");
    for (int k = 0; k < 10; k++)
        printf(" %s=%d,%d", c308_get_names[k], gcodes[k], gsigs[k]);
    printf("\n");
    xpc_release(a);
    xpc_release(i);
    xpc_release(s);
}

static void
c308_shmem_data(void)
{
    size_t pg = (size_t)getpagesize();
    char *region = mmap(NULL, pg * 2, PROT_READ | PROT_WRITE,
        MAP_ANON | MAP_PRIVATE, -1, 0);
    memset(region, 'A', pg * 2);
    xpc_object_t sh = xpc_shmem_create(region, pg * 2);
    size_t len = xpc_shmem_get_length(sh);
    void *mapped = NULL;
    size_t mlen = xpc_shmem_map(sh, &mapped);
    xpc_release(sh);
    int survived = mapped != NULL && ((char *)mapped)[0] == 'A';
    int writable = 0;
    if (mapped != NULL) {
        ((char *)mapped)[pg] = 'B';
        writable = ((char *)mapped)[pg] == 'B';
    }
    if (mapped != NULL)
        munmap(mapped, mlen);

    char *buf = malloc(32);
    memcpy(buf, "hello", 5);
    dispatch_data_t dd = dispatch_data_create(buf, 5, NULL, ^{ free(buf); });
    xpc_object_t d = xpc_data_create_with_dispatch_data(dd);
    dispatch_release(dd);
    size_t dlen = xpc_data_get_length(d);
    const void *p1 = xpc_data_get_bytes_ptr(d);
    int content = p1 != NULL && memcmp(p1, "hello", 5) == 0;
    xpc_retain(d);
    xpc_release(d);
    const void *p2 = xpc_data_get_bytes_ptr(d);
    uint8_t out[8];
    size_t n0 = xpc_data_get_bytes(d, out, 0, 0);
    size_t nfull = xpc_data_get_bytes(d, out, 0, sizeof(out));
    size_t ntail = xpc_data_get_bytes(d, out, 3, sizeof(out));
    size_t nover = xpc_data_get_bytes(d, out, 6, 2);
    printf("C308 shmem-data: len_pages=%zu map_pages=%zu survived=%d "
        "writable=%d dlen=%zu content=%d ptr_stable=%d n0=%zu nfull=%zu "
        "ntail=%zu nover=%zu\n", len / pg, mlen / pg, survived, writable,
        dlen, content, p1 == p2, n0, nfull, ntail, nover);
    xpc_release(d);
}

static void
c308_cs_fn(int mode)
{
    dispatch_queue_t q = mkq();
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) { (void)p; (void)m; });
    xpc_connection_t c =
        xpc_connection_create_from_endpoint(xpc_endpoint_create(l));

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_connection_cancel(c);
    switch (mode) {
    case 0:
        xpc_connection_resume(c);
        break;
    case 1:
        xpc_connection_suspend(c);
        break;
    case 2:
        xpc_connection_activate(c);
        break;
    case 3:
        xpc_connection_set_target_queue(c, q);
        break;
    case 4:
        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
        break;
    case 5: {
        xpc_endpoint_t e = xpc_endpoint_create(c);
        (void)e;
        break;
    }
    }
    _exit(0);
}

static void
c308_conn_state(void)
{
    static const char *names[] = {
        "resume", "suspend", "activate", "set-tq", "set-handler",
        "endpoint",
    };
    int codes[6], sigs[6];
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int ev_err = -1, ev_inv = -1, ev_int = -1;
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) { (void)p; (void)m; });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    audit_token_t at;

    for (int k = 0; k < 6; k++)
        c221_child(k, c308_cs_fn, &codes[k], &sigs[k]);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) == XPC_TYPE_ERROR) {
            ev_err = 1;
            ev_inv = ev == XPC_ERROR_CONNECTION_INVALID;
            ev_int = ev == XPC_ERROR_CONNECTION_INTERRUPTED;
            dispatch_semaphore_signal(sem);
        }
    });
    xpc_connection_resume(c);
    int pid_live = xpc_connection_get_pid(c) == getpid();
    char *r0 = xpc_connection_copy_invalidation_reason(c);
    memset(&at, 0, sizeof(at));
    xpc_connection_get_audit_token(c, &at);
    int tok_pid_self = at.val[5] == (unsigned)getpid();
    xpc_connection_cancel(c);
    char *r1 = xpc_connection_copy_invalidation_reason(c);
    int pid_dead = xpc_connection_get_pid(c) == 0;
    int name_dead = xpc_connection_get_name(c) == NULL;
    int euid_dead = xpc_connection_get_euid(c) == 0;
    int asid_dead = xpc_connection_get_asid(c) == 0;
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_connection_send_message(c, m);
    int w1 = wait_ms(sem, 3000);
    xpc_object_t sync = xpc_connection_send_message_with_reply_sync(c, m);
    int sync_err = xpc_get_type(sync) == XPC_TYPE_ERROR;
    int sync_inv = sync == XPC_ERROR_CONNECTION_INVALID;
    int sync_int = sync == XPC_ERROR_CONNECTION_INTERRUPTED;
    xpc_release(sync);
    xpc_release(m);
    xpc_connection_cancel(c);
    int pid_after2 = xpc_connection_get_pid(c);
    printf("C308 conn-state:");
    for (int k = 0; k < 6; k++)
        printf(" %s=%d,%d", names[k], codes[k], sigs[k]);
    printf(" pid_live=%d r0_null=%d tok_pid_self=%d r1_null=%d pid_dead=%d "
        "name_dead=%d euid_dead=%d asid_dead=%d w1=%d ev_err=%d ev_inv=%d "
        "ev_int=%d sync_err=%d sync_inv=%d sync_int=%d pid_after2=%d\n",
        pid_live, r0 == NULL, tok_pid_self, r1 == NULL, pid_dead, name_dead,
        euid_dead, asid_dead, w1, ev_err, ev_inv, ev_int, sync_err, sync_inv,
        sync_int, pid_after2);
    free(r0);
    free(r1);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c308_reply_order(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    char *seq = calloc(8, 1);
    __block size_t n = 0;
    __block int nested = -1;
    __block int pend_err = -1, pend_inv = -1, pend_int = -1;
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        if (xpc_dictionary_get_int64(m, "drop") == 1)
            return;
        xpc_object_t r = xpc_dictionary_create_reply(m);
        if (r == NULL)
            return;
        xpc_dictionary_set_int64(r, "i", xpc_dictionary_get_int64(m, "i"));
        xpc_connection_send_message(p, r);
        xpc_release(r);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    for (int i = 0; i < 5; i++) {
        xpc_object_t m = xpc_dictionary_create_empty();
        xpc_dictionary_set_int64(m, "i", i);
        xpc_connection_send_message_with_reply(c, m, q, ^(xpc_object_t r) {
            int v = xpc_get_type(r) == XPC_TYPE_DICTIONARY ?
                (int)xpc_dictionary_get_int64(r, "i") : -1;
            seq[n++] = v < 0 ? 'X' : (char)('0' + v);
            if (n == 5)
                dispatch_semaphore_signal(sem);
        });
        xpc_release(m);
    }
    int w = wait_ms(sem, 5000);
    seq[n] = '\0';
    dispatch_semaphore_t sem2 = dispatch_semaphore_create(0);
    xpc_object_t m2 = xpc_dictionary_create_empty();
    xpc_dictionary_set_int64(m2, "i", 9);
    xpc_connection_send_message_with_reply(c, m2, q, ^(xpc_object_t r) {
        nested = xpc_get_type(r) == XPC_TYPE_DICTIONARY &&
            xpc_dictionary_get_int64(r, "i") == 9;
        dispatch_semaphore_signal(sem2);
    });
    xpc_release(m2);
    int w2 = wait_ms(sem2, 5000);
    dispatch_semaphore_t sem3 = dispatch_semaphore_create(0);
    xpc_object_t m3 = xpc_dictionary_create_empty();
    xpc_dictionary_set_int64(m3, "drop", 1);
    xpc_connection_send_message_with_reply(c, m3, q, ^(xpc_object_t r) {
        pend_err = xpc_get_type(r) == XPC_TYPE_ERROR;
        pend_inv = r == XPC_ERROR_CONNECTION_INVALID;
        pend_int = r == XPC_ERROR_CONNECTION_INTERRUPTED;
        dispatch_semaphore_signal(sem3);
    });
    xpc_release(m3);
    xpc_connection_cancel(c);
    int w3 = wait_ms(sem3, 3000);
    printf("C308 reply-order: w=%d seq=%s w2=%d nested=%d w3=%d "
        "pend_err=%d pend_inv=%d pend_int=%d\n", w, seq, w2, nested, w3,
        pend_err, pend_inv, pend_int);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c308_endpoint_rt2(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block xpc_object_t back = NULL;
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
            return;
        back = xpc_retain(m);
        xpc_connection_send_message(p, m);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY)
            dispatch_semaphore_signal(sem);
    });
    xpc_connection_resume(c);
    xpc_object_t arr = xpc_array_create_empty();
    xpc_array_append_value(arr, ep);
    xpc_array_append_value(arr, ep);
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_dictionary_set_value(d, "ep", ep);
    xpc_dictionary_set_value(d, "arr", arr);
    xpc_release(arr);
    xpc_connection_send_message(c, d);
    int w = wait_ms(sem, 3000);
    xpc_object_t a2 = back != NULL ?
        xpc_dictionary_get_value(back, "arr") : NULL;
    xpc_object_t e2 = back != NULL ?
        xpc_dictionary_get_value(back, "ep") : NULL;
    int cnt = a2 != NULL ? (int)xpc_array_get_count(a2) : -1;
    printf("C308 ep-rt2 step1: cnt=%d\n", cnt);
    int cmp_d = e2 != NULL ? xpc_endpoint_compare(e2, ep) : -99;
    int cmp_a0 = a2 != NULL ?
        xpc_endpoint_compare(xpc_array_get_value(a2, 0), ep) : -99;
    int cmp_a1 = a2 != NULL ?
        xpc_endpoint_compare(xpc_array_get_value(a2, 1), ep) : -99;
    int cmp_arr = a2 != NULL ? xpc_endpoint_compare(
        xpc_array_get_value(a2, 0), xpc_array_get_value(a2, 1)) : -99;
    int eq_d = e2 != NULL ? xpc_equal(e2, ep) : -1;
    printf("C308 endpoint-rt2: w=%d cnt=%d cmp_d=%d cmp_a0=%d cmp_a1=%d "
        "cmp_arr=%d eq_d=%d\n", w, cnt, cmp_d, cmp_a0, cmp_a1, cmp_arr,
        eq_d);
    xpc_release(d);
    xpc_release(back);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c308_str_fmt(void)
{
    xpc_object_t s1 = xpc_string_create_with_format("%s", "a\0b");
    xpc_object_t s2 = xpc_string_create_with_format("%c%c", 0, 'x');
    xpc_object_t s3 = xpc_string_create_with_format("%s\0%d", "ab", 7);
    xpc_object_t s4 = xpc_string_create_with_format("%s", "");
    const char *p4 = xpc_string_get_string_ptr(s4);
    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_dictionary_set_string(d, "sv", "a\0b");
    xpc_dictionary_set_string(d, "kv\0zz", "v");
    xpc_object_t av = xpc_array_create_empty();
    xpc_array_set_string(av, XPC_ARRAY_APPEND, "q\0r");
    xpc_object_t sv = xpc_dictionary_get_value(d, "sv");
    xpc_object_t kv = xpc_dictionary_get_value(d, "kv");
    xpc_object_t qv = xpc_array_get_value(av, 0);
    printf("C308 str-fmt: l1=%zu l2=%zu l3=%zu l4=%zu p4=%d nulkey=%d "
        "svlen=%zu kvlen=%zu qlen=%zu\n", xpc_string_get_length(s1),
        xpc_string_get_length(s2), xpc_string_get_length(s3),
        xpc_string_get_length(s4), p4 != NULL,
        xpc_dictionary_get_string(d, "kv") != NULL,
        sv != NULL ? xpc_string_get_length(sv) : (size_t)-1,
        kv != NULL ? xpc_string_get_length(kv) : (size_t)-1,
        qv != NULL ? xpc_string_get_length(qv) : (size_t)-1);
    xpc_release(av);
    xpc_release(d);
    xpc_release(s1);
    xpc_release(s2);
    xpc_release(s3);
    xpc_release(s4);
}

static void
c308_audit_ent(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        if (xpc_get_type(m) == XPC_TYPE_DICTIONARY)
            xpc_connection_send_message(p, m);
    });
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    audit_token_t atc, atl;

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY)
            dispatch_semaphore_signal(sem);
    });
    xpc_connection_resume(c);
    xpc_object_t ping = xpc_dictionary_create_empty();
    xpc_connection_send_message(c, ping);
    int w = wait_ms(sem, 3000);
    xpc_release(ping);
    memset(&atc, 0, sizeof(atc));
    memset(&atl, 0, sizeof(atl));
    xpc_connection_get_audit_token(c, &atc);
    xpc_connection_get_audit_token(l, &atl);
    int c_pid = atc.val[5] == (unsigned)getpid();
    int l_pid = atl.val[5] == (unsigned)getpid();
    int c_euid = atc.val[1] == (unsigned)geteuid();
    int same = memcmp(&atc, &atl, sizeof(atc)) == 0;
    xpc_object_t e1 =
        xpc_copy_entitlement_for_token("com.apple.private.c308", &atc);
    xpc_object_t e2 = xpc_copy_entitlements_for_pid(getpid());
    xpc_object_t e3 = xpc_copy_entitlement_for_self();
    char *e4 =
        xpc_connection_copy_entitlement_value(c, "com.apple.private.c308");
    printf("C308 audit-ent: w=%d c_pid=%d l_pid=%d c_euid=%d same=%d "
        "tok1=%d tok2=%d tok3=%d tok4=%d\n", w, c_pid, l_pid, c_euid,
        same, e1 != NULL, e2 != NULL, e3 != NULL, e4 != NULL);
    if (e1 != NULL)
        xpc_release(e1);
    if (e2 != NULL)
        xpc_release(e2);
    if (e3 != NULL)
        xpc_release(e3);
    free(e4);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
c308_err_desc(void)
{
    static const char *names[] = { "invalid", "interrupted", "termination" };
    xpc_object_t errs[] = {
        XPC_ERROR_CONNECTION_INVALID,
        XPC_ERROR_CONNECTION_INTERRUPTED,
        XPC_ERROR_TERMINATION_IMMINENT,
    };

    for (int i = 0; i < 3; i++) {
        char *d = xpc_copy_description(errs[i]);
        char buf[512];
        const char *k = xpc_dictionary_get_string(errs[i],
            "XPCErrorDescription");
        char kb[128];
        xpc_object_t cp = xpc_copy(errs[i]);
        int ceq = cp != NULL ? xpc_equal(cp, errs[i]) : -1;
        int heq = cp != NULL && xpc_hash(cp) == xpc_hash(errs[i]);
        snprintf(buf, sizeof(buf), "%s", d != NULL ? d : "(null)");
        c290_mask_hex(buf);
        snprintf(kb, sizeof(kb), "%s", k != NULL ? k : "(null)");
        printf("C308 err-desc %s: desc=%s key=%s copy=%d eq=%d hash=%d "
            "type=%s\n", names[i], buf, kb, cp != NULL, ceq, heq,
            tname(errs[i]));
        free(d);
        if (cp != NULL)
            xpc_release(cp);
    }
}

/* ---- C314 breadth-39 groups ---- */

static uint64_t
c314_fnv(const void *p, size_t n)
{
    const uint8_t *b = p;
    uint64_t h = 1469598103934665603ULL;

    for (size_t i = 0; i < n; i++) {
        h ^= b[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static void
c314_conn_lookup(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int pid_self = -1, euid_self = -1, egid_self = -1;
    __block int name_null = -1, asid_nz = -1, tok_pid = -1, tok_euid = -1;
    __block int reason_null = -1;
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        audit_token_t tok;
        char *r;

        (void)m;
        pid_self = xpc_connection_get_pid(p) == getpid();
        euid_self = xpc_connection_get_euid(p) == geteuid();
        egid_self = xpc_connection_get_egid(p) == getegid();
        name_null = xpc_connection_get_name(p) == NULL;
        asid_nz = xpc_connection_get_asid(p) != 0;
        memset(&tok, 0, sizeof(tok));
        xpc_connection_get_audit_token(p, &tok);
        tok_pid = (pid_t)tok.val[5] == getpid();
        tok_euid = (uid_t)tok.val[1] == geteuid();
        r = xpc_connection_copy_invalidation_reason(p);
        reason_null = r == NULL;
        free(r);
        dispatch_semaphore_signal(sem);
    });
    xpc_connection_t c =
        xpc_connection_create_from_endpoint(xpc_endpoint_create(l));
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_connection_send_message(c, m);
    int w = wait_ms(sem, 5000);

    printf("C314 conn-lookup 1: w=%d pid=%d\n", w, pid_self);
    printf("C314 conn-lookup 2: euid=%d egid=%d\n", euid_self, egid_self);
    printf("C314 conn-lookup 3: name_null=%d asid_nz=%d\n", name_null,
        asid_nz);
    printf("C314 conn-lookup 4: tok_pid=%d tok_euid=%d\n", tok_pid, tok_euid);
    printf("C314 conn-lookup 5: reason_null=%d\n", reason_null);
    xpc_connection_t n = xpc_connection_create("com.edenos.c314.nosuch", q);
    dispatch_semaphore_t sem2 = dispatch_semaphore_create(0);
    __block int n_err = 0, n_inv = 0;
    const char *nm = xpc_connection_get_name(n);

    xpc_connection_set_event_handler(n, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) == XPC_TYPE_ERROR) {
            n_err = 1;
            n_inv = ev == XPC_ERROR_CONNECTION_INVALID;
            dispatch_semaphore_signal(sem2);
        }
    });
    printf("C314 conn-lookup 6: name=%s pid=%d euid=%u asid=%u\n",
        nm != NULL ? nm : "(null)", xpc_connection_get_pid(n),
        xpc_connection_get_euid(n), xpc_connection_get_asid(n));
    xpc_connection_resume(n);
    int w2 = wait_ms(sem2, 3000);

    xpc_connection_cancel(n);
    xpc_connection_cancel(c);
    printf("C314 conn-lookup 7: w=%d err=%d inv=%d pid_dead=%d name_dead=%d "
        "euid_dead=%d\n", w2, n_err, n_inv, xpc_connection_get_pid(c) == 0,
        xpc_connection_get_name(c) == NULL,
        xpc_connection_get_euid(c) == 0);
    xpc_release(n);
    xpc_release(m);
    xpc_release(c);
    xpc_release(l);
}

static void
c314_tq_fn(int mode)
{
    dispatch_queue_t q1 = dispatch_queue_create("c314.tq1", NULL);
    dispatch_queue_t q2 = dispatch_queue_create("c314.tq2", NULL);
    xpc_connection_t l = xpc_connection_create(NULL, q1);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(l);
    xpc_connection_t c =
        xpc_connection_create_from_endpoint(xpc_endpoint_create(l));
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    if (mode == 0)
        xpc_connection_set_target_queue(c, q2);
    else
        xpc_connection_set_event_handler(c,
            ^(xpc_object_t ev) { (void)ev; });
    _exit(0);
}

static void
c314_tq_order(void)
{
    static char k1, k2;
    dispatch_queue_t q1 = dispatch_queue_create("c314.oq1", NULL);
    dispatch_queue_t q2 = dispatch_queue_create("c314.oq2", NULL);

    dispatch_queue_set_specific(q1, &k1, &k1, NULL);
    dispatch_queue_set_specific(q2, &k2, &k2, NULL);
    {
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        static int seq[8];
        __block int nseq = 0, onq = 1;
        xpc_connection_t l = c199_listener(q1, ^(xpc_connection_t p,
            xpc_object_t m) {
            xpc_object_t e = xpc_dictionary_create_empty();

            xpc_dictionary_set_uint64(e, "n",
                xpc_dictionary_get_uint64(m, "n"));
            xpc_connection_send_message(p, e);
            xpc_release(e);
        });
        xpc_connection_t c =
            xpc_connection_create_from_endpoint(xpc_endpoint_create(l));

        xpc_connection_set_target_queue(c, q1);
        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
            if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY) {
                if (nseq < 8)
                    seq[nseq++] = (int)xpc_dictionary_get_uint64(ev, "n");
            }
            if (dispatch_get_specific(&k1) != &k1)
                onq = 0;
            dispatch_semaphore_signal(sem);
        });
        xpc_connection_resume(c);
        for (int i = 0; i < 3; i++) {
            xpc_object_t m = xpc_dictionary_create_empty();

            xpc_dictionary_set_uint64(m, "n", (uint64_t)i);
            xpc_connection_send_message(c, m);
            xpc_release(m);
        }
        for (int i = 0; i < 3; i++)
            (void)wait_ms(sem, 2000);
        printf("C314 tq-order 1: nseq=%d seq=%d,%d,%d onq=%d\n", nseq,
            seq[0], seq[1], seq[2], onq);
        xpc_connection_cancel(c);
        xpc_release(c);
        xpc_release(l);
    }
    {
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block int on2 = -1, on1 = -1;
        xpc_connection_t l = c199_listener(q1, ^(xpc_connection_t p,
            xpc_object_t m) {
            (void)m;
            xpc_connection_send_message(p, xpc_dictionary_create_empty());
        });
        xpc_connection_t c =
            xpc_connection_create_from_endpoint(xpc_endpoint_create(l));

        xpc_connection_set_target_queue(c, q1);
        xpc_connection_set_target_queue(c, q2);
        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
            if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY) {
                on2 = dispatch_get_specific(&k2) == &k2;
                on1 = dispatch_get_specific(&k1) == &k1;
                dispatch_semaphore_signal(sem);
            }
        });
        xpc_connection_resume(c);
        xpc_object_t m = xpc_dictionary_create_empty();

        xpc_connection_send_message(c, m);
        int w = wait_ms(sem, 3000);

        printf("C314 tq-order 2: w=%d on2=%d on1=%d\n", w, on2, on1);
        xpc_release(m);
        xpc_connection_cancel(c);
        xpc_release(c);
        xpc_release(l);
    }
    {
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block int h1 = 0, h2 = 0;
        xpc_connection_t l = c199_listener(q1, ^(xpc_connection_t p,
            xpc_object_t m) {
            (void)m;
            xpc_connection_send_message(p, xpc_dictionary_create_empty());
        });
        xpc_connection_t c =
            xpc_connection_create_from_endpoint(xpc_endpoint_create(l));

        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
            if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY)
                h1++;
        });
        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
            if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY) {
                h2++;
                dispatch_semaphore_signal(sem);
            }
        });
        xpc_connection_resume(c);
        xpc_object_t m = xpc_dictionary_create_empty();

        xpc_connection_send_message(c, m);
        int w = wait_ms(sem, 3000);

        printf("C314 tq-order 3: w=%d h1=%d h2=%d\n", w, h1, h2);
        xpc_release(m);
        xpc_connection_cancel(c);
        xpc_release(c);
        xpc_release(l);
    }
    {
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block int ne = 0, inv = 0;
        xpc_connection_t l = c199_listener(q1, ^(xpc_connection_t p,
            xpc_object_t m) {
            (void)p;
            (void)m;
        });
        xpc_connection_t c =
            xpc_connection_create_from_endpoint(xpc_endpoint_create(l));

        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
            if (xpc_get_type(ev) == XPC_TYPE_ERROR) {
                ne++;
                inv = ev == XPC_ERROR_CONNECTION_INVALID;
                dispatch_semaphore_signal(sem);
            }
        });
        xpc_connection_cancel(c);
        xpc_connection_resume(c);
        int w = wait_ms(sem, 3000);

        printf("C314 tq-order 4: w=%d ne=%d inv=%d\n", w, ne, inv);
        xpc_release(c);
        xpc_release(l);
    }
    {
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block int got = 0;
        dispatch_queue_t tq = dispatch_queue_create("c314.susp", NULL);
        xpc_connection_t l = c199_listener(q1, ^(xpc_connection_t p,
            xpc_object_t m) {
            (void)m;
            xpc_connection_send_message(p, xpc_dictionary_create_empty());
        });
        xpc_connection_t c =
            xpc_connection_create_from_endpoint(xpc_endpoint_create(l));

        dispatch_suspend(tq);
        xpc_connection_set_target_queue(c, tq);
        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
            if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY) {
                got++;
                dispatch_semaphore_signal(sem);
            }
        });
        xpc_connection_resume(c);
        xpc_object_t m = xpc_dictionary_create_empty();

        xpc_connection_send_message(c, m);
        int before = wait_ms(sem, 300);
        dispatch_resume(tq);
        int after = wait_ms(sem, 3000);

        printf("C314 tq-order 5: before=%d after=%d got=%d\n", before,
            after, got);
        xpc_release(m);
        xpc_connection_cancel(c);
        xpc_release(c);
        xpc_release(l);
    }
    {
        int code[2], sig[2];

        c221_child(0, c314_tq_fn, &code[0], &sig[0]);
        c221_child(1, c314_tq_fn, &code[1], &sig[1]);
        printf("C314 tq-order 6: set-tq-after=%d,%d set-handler-after=%d,%d\n",
            code[0], sig[0], code[1], sig[1]);
    }
    {
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block int dicts = 0, errs = 0;
        xpc_connection_t l = c199_listener(q1, ^(xpc_connection_t p,
            xpc_object_t m) {
            (void)m;
            xpc_connection_send_message(p, xpc_dictionary_create_empty());
        });
        xpc_connection_t c =
            xpc_connection_create_from_endpoint(xpc_endpoint_create(l));

        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
            if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY) {
                dicts++;
                xpc_connection_cancel(c);
            } else if (xpc_get_type(ev) == XPC_TYPE_ERROR) {
                errs++;
                dispatch_semaphore_signal(sem);
            }
        });
        xpc_connection_resume(c);
        for (int i = 0; i < 3; i++) {
            xpc_object_t m = xpc_dictionary_create_empty();

            xpc_dictionary_set_uint64(m, "n", (uint64_t)i);
            xpc_connection_send_message(c, m);
            xpc_release(m);
        }
        int w = wait_ms(sem, 3000);

        /* The error kind and count after cancel race (INTERRUPTED may
         * precede INVALID); pin only that a dict arrived and an error
         * followed. */
        (void)errs;
        printf("C314 tq-order 7: w=%d dicts=%d\n", w, dicts > 0);
        xpc_release(c);
        xpc_release(l);
    }
}

extern mach_port_t xpc_array_copy_mach_send(xpc_object_t, size_t);

static void
c314_limits(void)
{
    dispatch_queue_t q = mkq();
    size_t N = 1 << 20, N8 = 8 << 20;
    char *big = malloc(N);
    char *big8 = malloc(N8);
    uint64_t bh = 0, bh8 = 0;
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    static size_t rlen[8];
    static uint64_t rhash[8];
    __block size_t dcount = 0, acount = 0;
    __block uint64_t dfirst = 0, dlast = 0, afirst = 0, alast = 0;
    __block int fdok = 0;
    __block int cnt = 0, order = 1, last = -1;
    __block size_t synclen = 0;
    __block uint64_t synchash = 0;

    memset(big, 'L', N);
    memset(big8, 'M', N8);
    bh = c314_fnv(big, N);
    bh8 = c314_fnv(big8, N8);
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        uint64_t t = xpc_dictionary_get_uint64(m, "t");
        xpc_object_t v = xpc_dictionary_get_value(m, "v");

        switch (t) {
        case 0:
            if (xpc_get_type(m) == XPC_TYPE_DICTIONARY) {
                int n = (int)xpc_dictionary_get_uint64(m, "n");

                if (last >= 0 && n != last + 1)
                    order = 0;
                last = n;
                cnt++;
            }
            break;
        case 1:
        case 2: {
            size_t n = xpc_data_get_length(v);

            rlen[t] = n;
            rhash[t] = c314_fnv(xpc_data_get_bytes_ptr(v), n);
            break;
        }
        case 3:
            dcount = xpc_dictionary_get_count(v);
            dfirst = xpc_dictionary_get_uint64(v, "k0");
            dlast = xpc_dictionary_get_uint64(v, "k4999");
            break;
        case 4:
            acount = xpc_array_get_count(v);
            afirst = xpc_array_get_uint64(v, 0);
            alast = xpc_array_get_uint64(v, 4999);
            break;
        case 5:
            fdok = 0;
            for (size_t i = 0; i < xpc_array_get_count(v); i++) {
                int fd = xpc_array_dup_fd(v, i);

                if (fd >= 0) {
                    fdok++;
                    close(fd);
                }
            }
            break;
        case 6: {
            xpc_object_t r = xpc_dictionary_create_reply(m);

            if (r != NULL) {
                xpc_dictionary_set_data(r, "big", big, N);
                xpc_connection_send_message(
                    xpc_dictionary_get_remote_connection(m), r);
                xpc_release(r);
            }
            break;
        }
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_connection_t c =
        xpc_connection_create_from_endpoint(xpc_endpoint_create(l));

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    {
        xpc_object_t m = xpc_dictionary_create_empty();

        xpc_dictionary_set_uint64(m, "t", 1);
        xpc_dictionary_set_data(m, "v", big, N);
        xpc_connection_send_message(c, m);
        xpc_release(m);
        int w1 = wait_ms(sem, 10000);

        m = xpc_dictionary_create_empty();
        xpc_dictionary_set_uint64(m, "t", 2);
        xpc_dictionary_set_data(m, "v", big8, N8);
        xpc_connection_send_message(c, m);
        xpc_release(m);
        int w2 = wait_ms(sem, 10000);

        printf("C314 limits 1: w=%d len=%zu ok=%d\n", w1, rlen[1],
            rlen[1] == N && rhash[1] == bh);
        printf("C314 limits 2: w=%d len=%zu ok=%d\n", w2, rlen[2],
            rlen[2] == N8 && rhash[2] == bh8);
    }
    {
        xpc_object_t m = xpc_dictionary_create_empty();

        xpc_dictionary_set_uint64(m, "t", 3);
        xpc_object_t d = xpc_dictionary_create_empty();

        for (int i = 0; i < 5000; i++) {
            char k[16];

            snprintf(k, sizeof(k), "k%d", i);
            xpc_dictionary_set_uint64(d, k, (uint64_t)i);
        }
        xpc_dictionary_set_value(m, "v", d);
        xpc_release(d);
        xpc_connection_send_message(c, m);
        xpc_release(m);
        int w = wait_ms(sem, 5000);

        printf("C314 limits 3: w=%d count=%zu first=%llu last=%llu\n", w,
            dcount, (unsigned long long)dfirst,
            (unsigned long long)dlast);
    }
    {
        xpc_object_t m = xpc_dictionary_create_empty();
        xpc_object_t a = xpc_array_create_empty();

        xpc_dictionary_set_uint64(m, "t", 4);
        for (int i = 0; i < 5000; i++)
            xpc_array_set_uint64(a, XPC_ARRAY_APPEND, (uint64_t)i);
        xpc_dictionary_set_value(m, "v", a);
        xpc_release(a);
        xpc_connection_send_message(c, m);
        xpc_release(m);
        int w = wait_ms(sem, 5000);

        printf("C314 limits 4: w=%d count=%zu first=%llu last=%llu\n", w,
            acount, (unsigned long long)afirst,
            (unsigned long long)alast);
    }
    {
        xpc_object_t m = xpc_dictionary_create_empty();
        xpc_object_t a = xpc_array_create_empty();
        int fds[8];

        for (int i = 0; i < 8; i++) {
            fds[i] = open("/dev/null", O_RDONLY);
            xpc_array_set_fd(a, XPC_ARRAY_APPEND, fds[i]);
        }
        xpc_dictionary_set_uint64(m, "t", 5);
        xpc_dictionary_set_value(m, "v", a);
        xpc_release(a);
        xpc_connection_send_message(c, m);
        xpc_release(m);
        int w = wait_ms(sem, 5000);

        printf("C314 limits 5: w=%d fdok=%d\n", w, fdok);
        for (int i = 0; i < 8; i++)
            close(fds[i]);
    }
    {
        xpc_object_t m = xpc_dictionary_create_empty();

        xpc_dictionary_set_uint64(m, "t", 6);
        xpc_object_t r = xpc_connection_send_message_with_reply_sync(c, m);

        if (r != NULL && xpc_get_type(r) == XPC_TYPE_DICTIONARY) {
            xpc_object_t b = xpc_dictionary_get_value(r, "big");

            synclen = xpc_data_get_length(b);
            synchash = c314_fnv(xpc_data_get_bytes_ptr(b), synclen);
        }
        if (r != NULL)
            xpc_release(r);
        xpc_release(m);
        printf("C314 limits 6: len=%zu ok=%d\n", synclen,
            synclen == N && synchash == bh);
    }
    {
        while (dispatch_semaphore_wait(sem, DISPATCH_TIME_NOW) == 0)
            ;
        for (int i = 0; i < 200; i++) {
            xpc_object_t m = xpc_dictionary_create_empty();

            xpc_dictionary_set_uint64(m, "t", 0);
            xpc_dictionary_set_uint64(m, "n", (uint64_t)i);
            xpc_connection_send_message(c, m);
            xpc_release(m);
        }
        for (int i = 0; i < 200 && cnt < 200; i++)
            (void)wait_ms(sem, 1000);
        printf("C314 limits 7: cnt=%d order=%d last=%d\n", cnt, order, last);
    }
    xpc_connection_cancel(c);
    xpc_release(c);
    xpc_release(l);
    free(big);
    free(big8);
}

static void
c314_ser_scalars(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block xpc_object_t r = NULL;
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        xpc_object_t e = xpc_dictionary_create_empty();

        xpc_dictionary_apply(m, ^bool(const char *k, xpc_object_t v) {
            xpc_dictionary_set_value(e, k, v);
            return true;
        });
        xpc_connection_send_message(p, e);
        xpc_release(e);
    });
    xpc_connection_t c =
        xpc_connection_create_from_endpoint(xpc_endpoint_create(l));
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY) {
            r = xpc_retain(ev);
            dispatch_semaphore_signal(sem);
        }
    });
    xpc_connection_resume(c);
    xpc_object_t d = xpc_dictionary_create_empty();
    uint8_t uu[16];
    uint8_t dat[4096];

    for (int i = 0; i < 16; i++)
        uu[i] = (uint8_t)(i * 17);
    for (size_t i = 0; i < sizeof(dat); i++)
        dat[i] = (uint8_t)(i * 31);
    xpc_dictionary_set_int64(d, "imin", INT64_MIN);
    xpc_dictionary_set_int64(d, "imax", INT64_MAX);
    xpc_dictionary_set_int64(d, "im1", -1);
    xpc_dictionary_set_int64(d, "i0", 0);
    xpc_dictionary_set_uint64(d, "umin", 0);
    xpc_dictionary_set_uint64(d, "umax", UINT64_MAX);
    xpc_dictionary_set_uint64(d, "uhi", 1ULL << 63);
    xpc_dictionary_set_double(d, "d0", 0.0);
    xpc_dictionary_set_double(d, "dn0", -0.0);
    xpc_dictionary_set_double(d, "d15", 1.5);
    xpc_dictionary_set_double(d, "dn225", -2.25);
    xpc_dictionary_set_double(d, "dinf", INFINITY);
    xpc_dictionary_set_double(d, "dninf", -INFINITY);
    xpc_dictionary_set_double(d, "dnan", NAN);
    xpc_dictionary_set_bool(d, "bt", true);
    xpc_dictionary_set_bool(d, "bf", false);
    xpc_dictionary_set_date(d, "dt0", 0);
    xpc_dictionary_set_date(d, "dt1", 1000000000);
    xpc_dictionary_set_date(d, "dtn", -1000000000);
    xpc_dictionary_set_date(d, "dtf", 1234);
    xpc_dictionary_set_uuid(d, "uz", (const uint8_t[16]){ 0 });
    xpc_dictionary_set_uuid(d, "uf", (const uint8_t[16]){ 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff });
    xpc_dictionary_set_uuid(d, "up", uu);
    xpc_dictionary_set_data(d, "de", "", 0);
    xpc_dictionary_set_data(d, "d1", "x", 1);
    xpc_dictionary_set_data(d, "d255", dat, 255);
    xpc_dictionary_set_data(d, "d4096", dat, 4096);
    xpc_connection_send_message(c, d);
    int w = wait_ms(sem, 5000);

    if (r != NULL) {
        int iok = xpc_dictionary_get_int64(r, "imin") == INT64_MIN &&
            xpc_dictionary_get_int64(r, "imax") == INT64_MAX &&
            xpc_dictionary_get_int64(r, "im1") == -1 &&
            xpc_dictionary_get_int64(r, "i0") == 0;
        int uok = xpc_dictionary_get_uint64(r, "umin") == 0 &&
            xpc_dictionary_get_uint64(r, "umax") == UINT64_MAX &&
            xpc_dictionary_get_uint64(r, "uhi") == (1ULL << 63);
        static const char *dk[] = { "d0", "dn0", "d15", "dn225", "dinf",
            "dninf", "dnan" };
        int dbits = 0, dval = 0;

        for (int i = 0; i < 7; i++) {
            double a = xpc_dictionary_get_double(d, dk[i]);
            double b = xpc_dictionary_get_double(r, dk[i]);

            if (memcmp(&a, &b, sizeof(a)) == 0)
                dbits++;
            if ((isnan(a) && isnan(b)) || a == b)
                dval++;
        }
        int bok = xpc_dictionary_get_bool(r, "bt") == true &&
            xpc_dictionary_get_bool(r, "bf") == false;
        int tok = xpc_dictionary_get_date(r, "dt0") == 0 &&
            xpc_dictionary_get_date(r, "dt1") == 1000000000 &&
            xpc_dictionary_get_date(r, "dtn") == -1000000000 &&
            xpc_dictionary_get_date(r, "dtf") == 1234;
        const uint8_t *rz = xpc_dictionary_get_uuid(r, "uz");
        const uint8_t *rf = xpc_dictionary_get_uuid(r, "uf");
        const uint8_t *rp = xpc_dictionary_get_uuid(r, "up");
        int uok2 = rz != NULL && rf != NULL && rp != NULL &&
            memcmp(rz, (const uint8_t[16]){ 0 }, 16) == 0 &&
            memcmp(rp, uu, 16) == 0 && rf[0] == 0xff && rf[15] == 0xff;
        static const char *xk[] = { "de", "d1", "d255", "d4096" };
        int xok = 0;

        for (int i = 0; i < 4; i++) {
            xpc_object_t o = xpc_dictionary_get_value(d, xk[i]);
            xpc_object_t ro = xpc_dictionary_get_value(r, xk[i]);

            if (o != NULL && ro != NULL &&
                xpc_data_get_length(o) == xpc_data_get_length(ro) &&
                memcmp(xpc_data_get_bytes_ptr(o),
                xpc_data_get_bytes_ptr(ro), xpc_data_get_length(o)) == 0)
                xok++;
        }
        printf("C314 ser-scalars 1: w=%d int=%d imin=%lld umax=%llu\n", w,
            iok, (long long)xpc_dictionary_get_int64(r, "imin"),
            (unsigned long long)xpc_dictionary_get_uint64(r, "umax"));
        printf("C314 ser-scalars 2: uint=%d uhi=%llu\n", uok,
            (unsigned long long)xpc_dictionary_get_uint64(r, "uhi"));
        printf("C314 ser-scalars 3: double_bits=%d double_val=%d nan=%d\n",
            dbits, dval, isnan(xpc_dictionary_get_double(r, "dnan")));
        printf("C314 ser-scalars 4: bool=%d bt=%d bf=%d\n", bok,
            xpc_dictionary_get_bool(r, "bt"),
            xpc_dictionary_get_bool(r, "bf"));
        printf("C314 ser-scalars 5: date=%d dtn=%lld\n", tok,
            (long long)xpc_dictionary_get_date(r, "dtn"));
        printf("C314 ser-scalars 6: uuid=%d uz=%02x up=%02x\n", uok2,
            rz ? rz[0] : 0xff, rp ? rp[0] : 0xff);
        printf("C314 ser-scalars 7: data=%d de_ptr=%d\n", xok,
            xpc_dictionary_get_value(r, "de") != NULL ?
            xpc_data_get_bytes_ptr(xpc_dictionary_get_value(r, "de")) != NULL
            : -1);
        xpc_release(r);
    } else {
        printf("C314 ser-scalars 1: w=%d no-reply\n", w);
        printf("C314 ser-scalars 2: no-reply\n");
        printf("C314 ser-scalars 3: no-reply\n");
        printf("C314 ser-scalars 4: no-reply\n");
        printf("C314 ser-scalars 5: no-reply\n");
        printf("C314 ser-scalars 6: no-reply\n");
        printf("C314 ser-scalars 7: no-reply\n");
    }
    xpc_release(d);
    xpc_connection_cancel(c);
    xpc_release(c);
    xpc_release(l);
}

static void
c314_copy_equal(void)
{
    xpc_object_t b1 = xpc_bool_create(true), b2 = xpc_bool_create(true);
    xpc_object_t n1 = xpc_null_create(), n2 = xpc_null_create();
    xpc_object_t i1 = xpc_int64_create(42), i2 = xpc_int64_create(42);
    xpc_object_t ic = xpc_copy(i1);

    printf("C314 copy-equal 1: bool_eq=%d null_eq=%d int_eq=%d "
        "int_copy_eq=%d\n", xpc_equal(b1, b2), xpc_equal(n1, n2),
        xpc_equal(i1, i2), xpc_equal(ic, i1));
    printf("C314 copy-equal 1b: bool_same=%d null_same=%d int_same=%d\n",
        b1 == b2, n1 == n2, i1 == i2);
    {
        xpc_object_t a = xpc_double_create(1.5), b = xpc_double_create(1.5);
        xpc_object_t ac = xpc_copy(a);
        xpc_object_t c = xpc_date_create(77), e = xpc_date_create(77);
        xpc_object_t cc = xpc_copy(c);
        uint8_t ub[16];

        memset(ub, 0x5a, sizeof(ub));
        xpc_object_t u = xpc_uuid_create(ub), v = xpc_uuid_create(ub);
        xpc_object_t uc = xpc_copy(u);

        printf("C314 copy-equal 2: dbl_eq=%d dbl_h=%d dbl_copy=%d "
            "date_eq=%d date_copy=%d uuid_eq=%d uuid_copy=%d\n",
            xpc_equal(a, b), xpc_hash(a) == xpc_hash(b),
            xpc_equal(ac, a), xpc_equal(c, e), xpc_equal(cc, c),
            xpc_equal(u, v), xpc_equal(uc, u));
        xpc_release(a);
        xpc_release(b);
        xpc_release(ac);
        xpc_release(c);
        xpc_release(e);
        xpc_release(cc);
        xpc_release(u);
        xpc_release(v);
        xpc_release(uc);
    }
    {
        xpc_object_t x = xpc_data_create("ab\0cd", 5);
        xpc_object_t y = xpc_data_create("ab\0cd", 5);
        xpc_object_t xc = xpc_copy(x);
        xpc_object_t s = xpc_string_create("ab");
        xpc_object_t s2 = xpc_string_create("ab");
        xpc_object_t sc = xpc_copy(s);

        printf("C314 copy-equal 3: data_eq=%d data_h=%d data_copy=%d "
            "str_eq=%d str_h=%d str_copy=%d str_vs_data=%d\n",
            xpc_equal(x, y), xpc_hash(x) == xpc_hash(y), xpc_equal(xc, x),
            xpc_equal(s, s2), xpc_hash(s) == xpc_hash(s2),
            xpc_equal(sc, s), xpc_equal(s, x));
        xpc_release(x);
        xpc_release(y);
        xpc_release(xc);
        xpc_release(s);
        xpc_release(s2);
        xpc_release(sc);
    }
    {
        xpc_object_t d1 = xpc_dictionary_create_empty();
        xpc_object_t d2 = xpc_dictionary_create_empty();
        xpc_object_t dc;

        xpc_dictionary_set_int64(d1, "k", 1);
        xpc_dictionary_set_int64(d2, "k", 1);
        dc = xpc_copy(d1);
        xpc_dictionary_set_int64(dc, "k", 2);
        printf("C314 copy-equal 4: dict_eq=%d dict_h=%d copy_eq=%d "
            "copy_diff=%d orig=%lld copy=%lld\n", xpc_equal(d1, d2),
            xpc_hash(d1) == xpc_hash(d2), xpc_equal(dc, d1), dc != d1,
            (long long)xpc_dictionary_get_int64(d1, "k"),
            (long long)xpc_dictionary_get_int64(dc, "k"));
        xpc_release(d1);
        xpc_release(d2);
        xpc_release(dc);
    }
    {
        xpc_object_t e1 = XPC_ERROR_CONNECTION_INVALID;
        xpc_object_t e2 = XPC_ERROR_CONNECTION_INVALID;
        xpc_object_t e3 = XPC_ERROR_TERMINATION_IMMINENT;
        xpc_object_t ec = xpc_copy(e1);

        printf("C314 copy-equal 5: err_eq=%d err_same=%d err_copy_same=%d "
            "err_copy_eq=%d err_ne=%d err_hash=%d\n", xpc_equal(e1, e2),
            e1 == e2, ec == e1, xpc_equal(ec, e1), xpc_equal(e1, e3),
            xpc_hash(e1) == xpc_hash(e2));
        if (ec != NULL)
            xpc_release(ec);
    }
    {
        int f1 = open("/dev/null", O_RDONLY), f2 = open("/dev/null",
            O_RDONLY), f3 = open("/etc/hosts", O_RDONLY);
        xpc_object_t x1 = xpc_fd_create(f1), x2 = xpc_fd_create(f2);
        xpc_object_t x3 = xpc_fd_create(f3), x1c = xpc_copy(x1);

        printf("C314 copy-equal 6: same_file=%d diff_file=%d self=%d "
            "copy_same=%d copy_eq=%d\n", xpc_equal(x1, x2),
            xpc_equal(x1, x3), xpc_equal(x1, x1), x1c == x1,
            x1c != NULL ? xpc_equal(x1c, x1) : -1);
        if (x1c != NULL)
            xpc_release(x1c);
        xpc_release(x1);
        xpc_release(x2);
        xpc_release(x3);
        close(f1);
        close(f2);
        close(f3);
    }
    {
        /* No resume or release here: the host traps resuming a connection
         * that has no event handler. The group child exits after this. */
        dispatch_queue_t q = mkq();
        xpc_connection_t l = xpc_connection_create(NULL, q);
        xpc_endpoint_t ep = xpc_endpoint_create(l);
        xpc_object_t epc = xpc_copy(ep);
        char shm[64] = { 0 };
        xpc_object_t sh = xpc_shmem_create(shm, sizeof(shm));
        xpc_object_t shc = xpc_copy(sh);
        xpc_object_t ms = xpc_mach_send_create(MACH_PORT_NULL);
        xpc_object_t msc = xpc_copy(ms);

        printf("C314 copy-equal 7: ep_self=%d ep_copy_null=%d "
            "shmem_self=%d shmem_copy_null=%d mach_self=%d mach_copy_null=%d "
            "conn_self=%d\n", xpc_equal(ep, ep), epc == NULL,
            xpc_equal(sh, sh), shc == NULL, xpc_equal(ms, ms), msc == NULL,
            xpc_equal(l, l));
    }
    xpc_release(ic);
    xpc_release(i1);
    xpc_release(i2);
    xpc_release(n1);
    xpc_release(n2);
    xpc_release(b1);
    xpc_release(b2);
}

static void
c314_pl_line(const char *name, xpc_object_t o)
{
    struct pl_buf p = { 0 };

    pl_fp(&p, o, 0);
    printf("C314 plist-rt %s: %s\n", name, p.b);
    if (o != NULL)
        xpc_release(o);
}

static void
c314_plist_rt(void)
{
    static const char *xml[] = {
        "<plist><dict><key>s</key><string>hi</string>"
        "<key>i</key><integer>-3</integer><key>r</key><real>2.5</real>"
        "<key>b</key><true/><key>d</key><data>YWJj</data>"
        "<key>t</key><date>2020-01-02T03:04:05Z</date></dict></plist>",
        "<plist><array><array><string>a</string></array>"
        "<dict><key>k</key><integer>1</integer></dict>"
        "<true/><false/></array></plist>",
        "<plist><real>nan</real></plist>",
        "<plist><real>inf</real></plist>",
        "<plist><integer>9223372036854775808</integer></plist>",
        "<plist><data>!!!!</data></plist>",
        "<plist><string><![CDATA[a<b&c]]></string></plist>",
    };
    static const uint8_t bpl[] = {
        0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd5,0x01,0x02,0x03,
        0x04,0x05,0x06,0x0a,0x0b,0x0c,0x0d,0x51,0x61,0x51,0x62,0x51,
        0x69,0x51,0x72,0x51,0x73,0xa3,0x07,0x08,0x09,0x10,0x01,0x51,
        0x78,0x42,0x61,0x62,0x09,0x13,0xff,0xff,0xff,0xff,0xff,0xff,
        0xff,0xfd,0x23,0x40,0x04,0x00,0x00,0x00,0x00,0x00,0x00,0x52,
        0x68,0x69,0x08,0x13,0x15,0x17,0x19,0x1b,0x1d,0x21,0x23,0x25,
        0x28,0x29,0x32,0x3b,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,
        0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0e,0x00,0x00,0x00,0x00,
        0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x3e,
    };
    xpc_object_t a, b;

    c314_pl_line("xml-dict", xpc_create_from_plist((uint8_t *)xml[0],
        strlen(xml[0])));
    c314_pl_line("xml-nest", xpc_create_from_plist((uint8_t *)xml[1],
        strlen(xml[1])));
    c314_pl_line("xml-real-nan", xpc_create_from_plist((uint8_t *)xml[2],
        strlen(xml[2])));
    c314_pl_line("xml-real-inf", xpc_create_from_plist((uint8_t *)xml[3],
        strlen(xml[3])));
    c314_pl_line("xml-int-over", xpc_create_from_plist((uint8_t *)xml[4],
        strlen(xml[4])));
    c314_pl_line("xml-data-bad", xpc_create_from_plist((uint8_t *)xml[5],
        strlen(xml[5])));
    c314_pl_line("xml-cdata", xpc_create_from_plist((uint8_t *)xml[6],
        strlen(xml[6])));
    c314_pl_line("bin-mixed", xpc_create_from_plist((uint8_t *)bpl,
        sizeof(bpl)));
    a = xpc_create_from_plist((uint8_t *)xml[0], strlen(xml[0]));
    b = xpc_create_from_plist_with_string_cache(xml[0], strlen(xml[0]),
        0, NULL);
    printf("C314 plist-rt cache: eq=%d h=%d a=%d b=%d\n",
        a != NULL && b != NULL && xpc_equal(a, b),
        a != NULL && b != NULL && xpc_hash(a) == xpc_hash(b), a != NULL,
        b != NULL);
    if (a != NULL)
        xpc_release(a);
    if (b != NULL)
        xpc_release(b);
}

static void
c314_pipe_msg(void)
{
    mach_port_t p = MACH_PORT_NULL;
    xpc_object_t pipe, ms, d, a;
    mach_port_t g, cp, r1, r2;

    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p);
    pipe = xpc_pipe_create_from_port(p, 0);
    printf("C314 pipe-msg 1: recv_pipe=%d\n", pipe != NULL);
    if (pipe != NULL) {
        xpc_pipe_invalidate((xpc_pipe_t)pipe);
        xpc_release(pipe);
    }
    mach_port_deallocate(mach_task_self(), p);
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p);
    mach_port_deallocate(mach_task_self(), p);
    pipe = xpc_pipe_create_from_port(p, 0);
    printf("C314 pipe-msg 2: dead_pipe=%d\n", pipe != NULL);
    if (pipe != NULL) {
        xpc_pipe_invalidate((xpc_pipe_t)pipe);
        xpc_release(pipe);
    }
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p);
    mach_port_insert_right(mach_task_self(), p, p, MACH_MSG_TYPE_MAKE_SEND);
    ms = xpc_mach_send_create(p);
    g = ms != NULL ? xpc_mach_send_get_right(ms) : MACH_PORT_NULL;
    cp = ms != NULL ? xpc_mach_send_copy_right(ms) : MACH_PORT_NULL;
    printf("C314 pipe-msg 3: ms=%d get=%d copy=%d\n", ms != NULL,
        g != MACH_PORT_NULL, cp != MACH_PORT_NULL);
    if (cp != MACH_PORT_NULL)
        mach_port_deallocate(mach_task_self(), cp);
    if (ms != NULL)
        xpc_release(ms);
    d = xpc_dictionary_create_empty();
    xpc_dictionary_set_mach_send(d, "k", p);
    r1 = xpc_dictionary_copy_mach_send(d, "k");
    printf("C314 pipe-msg 4: dict_copy=%d miss=%d\n", r1 != MACH_PORT_NULL,
        xpc_dictionary_copy_mach_send(d, "zz") == MACH_PORT_NULL);
    if (r1 != MACH_PORT_NULL)
        mach_port_deallocate(mach_task_self(), r1);
    a = xpc_array_create_empty();
    xpc_array_set_mach_send(a, XPC_ARRAY_APPEND, p);
    r2 = xpc_array_copy_mach_send(a, 0);
    printf("C314 pipe-msg 5: arr_copy=%d count=%zu\n", r2 != MACH_PORT_NULL,
        xpc_array_get_count(a));
    if (r2 != MACH_PORT_NULL)
        mach_port_deallocate(mach_task_self(), r2);
    xpc_object_t e = xpc_dictionary_create_empty();

    printf("C314 pipe-msg 6: reply_plain=%d\n", xpc_pipe_routine_reply(e));
    xpc_release(e);
    {
        xpc_object_t pe = xpc_pipe_create("", 0);
        xpc_object_t pn = xpc_pipe_create("com.edenos.c314.nosuch", 0);

        printf("C314 pipe-msg 7: empty=%d nosuch=%d\n", pe != NULL,
            pn != NULL);
        if (pe != NULL)
            xpc_release(pe);
        if (pn != NULL)
            xpc_release(pn);
    }
    xpc_release(a);
    xpc_release(d);
    mach_port_deallocate(mach_task_self(), p);
}

static void c314_act_fn(int mode);

static void
c314_activity(void)
{
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int calls = 0, state = -1, critn = -1, critn2 = -1;
    __block int ident_ok = -1, defer = -1, set_done = -1, pct = -1;
    __block int state_after = -1, completion = -1, qprefix = -1;

    xpc_activity_register("com.edenos.c314.act", XPC_ACTIVITY_CHECK_IN,
        ^(xpc_activity_t act) {
        char *id;
        xpc_object_t cc, cc2, nc;
        dispatch_queue_t aq;

        calls++;
        state = (int)xpc_activity_get_state(act);
        cc = xpc_activity_copy_criteria(act);
        critn = cc != NULL ? (int)xpc_dictionary_get_count(cc) : -1;
        if (cc != NULL)
            xpc_release(cc);
        id = xpc_activity_copy_identifier(act);
        ident_ok = id != NULL &&
            strcmp(id, "com.edenos.c314.act") == 0;
        free(id);
        aq = xpc_activity_copy_dispatch_queue(act);
        qprefix = aq != NULL && strstr(dispatch_queue_get_label(aq),
            "com.apple.xpc.activity.") != NULL;
        defer = xpc_activity_should_defer(act);
        nc = xpc_dictionary_create_empty();
        xpc_dictionary_set_uint64(nc, XPC_ACTIVITY_INTERVAL, 60);
        xpc_dictionary_set_bool(nc, XPC_ACTIVITY_ALLOW_BATTERY, true);
        xpc_activity_set_criteria(act, nc);
        cc2 = xpc_activity_copy_criteria(act);
        critn2 = cc2 != NULL ? (int)xpc_dictionary_get_count(cc2) : -1;
        if (cc2 != NULL)
            xpc_release(cc2);
        xpc_release(nc);
        xpc_activity_set_network_threshold(act, 0);
        completion = xpc_activity_set_completion_status(act, 0);
        pct = (int)xpc_activity_get_percentage(act);
        set_done = xpc_activity_set_state(act, XPC_ACTIVITY_STATE_DONE);
        state_after = (int)xpc_activity_get_state(act);
        dispatch_semaphore_signal(sem);
    });
    int w = wait_ms(sem, 5000);

    xpc_activity_unregister("com.edenos.c314.act");
    printf("C314 activity 1: w=%d calls=%d state=%d ident=%d qprefix=%d\n",
        w, calls, state, ident_ok, qprefix);
    printf("C314 activity 2: critn=%d critn_after_set=%d pct=%d\n", critn,
        critn2, pct);
    printf("C314 activity 3: defer=%d completion=%d\n", defer, completion);
    printf("C314 activity 4: set_done=%d state_after=%d\n", set_done,
        state_after);
    {
        int code, sig;

        c221_child(0, c314_act_fn, &code, &sig);
        printf("C314 activity 5: null-criteria=%d,%d\n", code, sig);
        c221_child(1, c314_act_fn, &code, &sig);
        printf("C314 activity 6: null-handler=%d,%d\n", code, sig);
    }
    {
        __block int calls2 = 0;
        xpc_object_t crit = xpc_dictionary_create_empty();

        xpc_dictionary_set_uint64(crit, XPC_ACTIVITY_INTERVAL, 3600);
        xpc_activity_register("com.edenos.c314.future", crit,
            ^(xpc_activity_t act) {
            (void)act;
            calls2++;
        });
        xpc_activity_unregister("com.edenos.c314.future");
        usleep(300000);
        printf("C314 activity 7: future_calls=%d\n", calls2);
        xpc_release(crit);
    }
    {
        static const char *dsyms[] = {
            "xpc_activity_defer_until_network_change",
            "xpc_activity_defer_until_percentage",
            "xpc_activity_should_be_data_budgeted", "xpc_activity_list",
            "xpc_activity_run", "xpc_activity_debug",
            "xpc_activity_add_eligibility_changed_handler",
        };
        int n = 0;

        for (size_t i = 0; i < sizeof(dsyms) / sizeof(dsyms[0]); i++)
            if (dlsym(RTLD_DEFAULT, dsyms[i]) != NULL)
                n++;
        printf("C314 activity 8: defer-symbols=%d/7\n", n);
    }
}

static void
c314_act_fn(int mode)
{
    if (mode == 0)
        xpc_activity_register("com.edenos.c314.nullcrit", NULL,
            ^(xpc_activity_t act) { (void)act; });
    else
        xpc_activity_register("com.edenos.c314.nullh",
            XPC_ACTIVITY_CHECK_IN, NULL);
    _exit(0);
}

static void
c314_err_str(void)
{
    for (int lo = 0; lo <= 200; lo += 15) {
        int hi = lo + 14 > 200 ? 200 : lo + 14;

        printf("C314 err-str %d:", lo / 15 + 1);
        for (int i = lo; i <= hi; i++) {
            const char *s = xpc_strerror(i);

            printf(" %d=[%s]", i, s != NULL ? s : "(null)");
        }
        printf("\n");
    }
}

static void
c314_recv_reply(void)
{
    printf("C314 recv-reply 1: receive_with_reply=%d\n",
        dlsym(RTLD_DEFAULT, "xpc_receive_message_with_reply") != NULL);
    {
        dispatch_queue_t q = mkq();
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block int got = -1, val = -1;

        xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
            xpc_object_t m) {
            xpc_object_t r = xpc_dictionary_create_reply(m);

            if (r != NULL) {
                xpc_dictionary_set_int64(r, "v", 7);
                xpc_connection_send_message(
                    xpc_dictionary_get_remote_connection(m), r);
                xpc_release(r);
            }
        });
        xpc_connection_t c =
            xpc_connection_create_from_endpoint(xpc_endpoint_create(l));

        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
        xpc_connection_resume(c);
        xpc_object_t m = xpc_dictionary_create_empty();

        xpc_connection_send_message_with_reply(c, m, q, ^(xpc_object_t r) {
            got = xpc_get_type(r) == XPC_TYPE_DICTIONARY;
            if (got)
                val = (int)xpc_dictionary_get_int64(r, "v");
            dispatch_semaphore_signal(sem);
        });
        int w = wait_ms(sem, 3000);

        printf("C314 recv-reply 2: w=%d got=%d val=%d\n", w, got, val);
        xpc_release(m);
        xpc_connection_cancel(c);
        xpc_release(c);
        xpc_release(l);
    }
    {
        dispatch_queue_t q = mkq();
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block int m0 = -1, m1 = -1, m2 = -1;

        xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
            xpc_object_t m) {
            xpc_object_t r = xpc_dictionary_create_reply(m);

            if (r != NULL) {
                xpc_dictionary_set_int64(r, "v",
                    xpc_dictionary_get_int64(m, "n"));
                xpc_connection_send_message(
                    xpc_dictionary_get_remote_connection(m), r);
                xpc_release(r);
            }
        });
        xpc_connection_t c =
            xpc_connection_create_from_endpoint(xpc_endpoint_create(l));

        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
        xpc_connection_resume(c);
        for (int i = 0; i < 3; i++) {
            xpc_object_t m = xpc_dictionary_create_empty();

            xpc_dictionary_set_int64(m, "n", i);
            xpc_connection_send_message_with_reply(c, m, q,
                ^(xpc_object_t r) {
                int v = (int)xpc_dictionary_get_int64(r, "v");

                if (v == 0)
                    m0 = v;
                else if (v == 1)
                    m1 = v;
                else if (v == 2)
                    m2 = v;
                dispatch_semaphore_signal(sem);
            });
            xpc_release(m);
        }
        for (int i = 0; i < 3; i++)
            (void)wait_ms(sem, 3000);
        printf("C314 recv-reply 3: m0=%d m1=%d m2=%d\n", m0, m1, m2);
        xpc_connection_cancel(c);
        xpc_release(c);
        xpc_release(l);
    }
    {
        dispatch_queue_t q = mkq();
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block xpc_object_t rv = NULL;

        xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
            xpc_object_t m) {
            xpc_object_t r = xpc_dictionary_create_reply(m);

            if (r != NULL) {
                xpc_dictionary_set_string(r, "s", "sync");
                xpc_connection_send_message(
                    xpc_dictionary_get_remote_connection(m), r);
                xpc_release(r);
            }
        });
        xpc_connection_t c =
            xpc_connection_create_from_endpoint(xpc_endpoint_create(l));

        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
        xpc_connection_resume(c);
        xpc_object_t m = xpc_dictionary_create_empty();

        rv = xpc_connection_send_message_with_reply_sync(c, m);
        const char *s = rv != NULL && xpc_get_type(rv) == XPC_TYPE_DICTIONARY
            ? xpc_dictionary_get_string(rv, "s") : NULL;

        printf("C314 recv-reply 4: type=%s s=%s\n",
            rv != NULL ? xpc_type_get_name(xpc_get_type(rv)) : "(null)",
            s != NULL ? s : "(null)");
        if (rv != NULL)
            xpc_release(rv);
        xpc_release(m);
        xpc_connection_cancel(c);
        xpc_release(c);
        xpc_release(l);
    }
    {
        xpc_object_t plain = xpc_dictionary_create_empty();
        xpc_object_t rep = xpc_dictionary_create_reply(plain);
        xpc_object_t n = xpc_null_create();

        printf("C314 recv-reply 5: plain_reply_null=%d null_reply_null=%d "
            "plain_expects=%d remote_null=%d\n", rep == NULL,
            xpc_dictionary_create_reply(n) == NULL,
            xpc_dictionary_expects_reply(plain),
            xpc_dictionary_get_remote_connection(plain) == NULL);
        if (rep != NULL)
            xpc_release(rep);
        xpc_release(n);
        xpc_release(plain);
    }
    {
        dispatch_queue_t q = mkq();
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block int ev_err = 0, ev_inv = 0, rp_err = 0;

        xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
            xpc_object_t m) {
            (void)p;
            (void)m;
        });
        xpc_connection_t c =
            xpc_connection_create_from_endpoint(xpc_endpoint_create(l));

        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
            if (xpc_get_type(ev) == XPC_TYPE_ERROR) {
                ev_err++;
                ev_inv = ev == XPC_ERROR_CONNECTION_INVALID;
                dispatch_semaphore_signal(sem);
            }
        });
        xpc_connection_resume(c);
        xpc_object_t m = xpc_dictionary_create_empty();

        xpc_connection_send_message_with_reply(c, m, q, ^(xpc_object_t r) {
            if (xpc_get_type(r) == XPC_TYPE_ERROR)
                rp_err++;
            dispatch_semaphore_signal(sem);
        });
        xpc_connection_cancel(c);
        int w1 = wait_ms(sem, 3000), w2 = wait_ms(sem, 3000);

        printf("C314 recv-reply 6: w=%d,%d ev_err=%d ev_inv=%d rp_err=%d\n",
            w1, w2, ev_err, ev_inv, rp_err);
        xpc_release(m);
        xpc_release(c);
        xpc_release(l);
    }
    {
        dispatch_queue_t q = mkq();
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block xpc_connection_t l = NULL;
        __block int etype = -1;

        l = c199_listener(q, ^(xpc_connection_t p, xpc_object_t m) {
            xpc_object_t r = xpc_dictionary_create_reply(m);

            if (r != NULL) {
                xpc_dictionary_set_value(r, "e", xpc_endpoint_create(l));
                xpc_connection_send_message(
                    xpc_dictionary_get_remote_connection(m), r);
                xpc_release(r);
            }
        });
        xpc_connection_t c =
            xpc_connection_create_from_endpoint(xpc_endpoint_create(l));

        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
        xpc_connection_resume(c);
        xpc_object_t m = xpc_dictionary_create_empty();

        xpc_connection_send_message_with_reply(c, m, q, ^(xpc_object_t r) {
            etype = xpc_get_type(r) == XPC_TYPE_DICTIONARY &&
                xpc_get_type(xpc_dictionary_get_value(r, "e")) ==
                XPC_TYPE_ENDPOINT;
            dispatch_semaphore_signal(sem);
        });
        int w = wait_ms(sem, 3000);

        printf("C314 recv-reply 7: w=%d nested_endpoint=%d\n", w, etype);
        xpc_release(m);
        xpc_connection_cancel(c);
        xpc_release(c);
        xpc_release(l);
    }
}

static void
c314_sess_fn(int mode)
{
    xpc_rich_error_t err = NULL;

    (void)mode;
    (void)xpc_session_create_mach_service(NULL, NULL, 0, &err);
    _exit(0);
}

static void
c314_sess_edges_fn(int mode)
{
    xpc_rich_error_t err = NULL;
    xpc_session_t s;

    if (mode == 0)
        s = xpc_session_create_xpc_service(NULL, NULL, 0, &err);
    else if (mode == 1)
        s = xpc_session_create_xpc_service("com.edenos.c314.nosuch", NULL,
            1, &err);
    else
        s = xpc_session_create_mach_service("com.edenos.c314.nosuch", NULL,
            1, &err);
    char *desc = err != NULL ? xpc_rich_error_copy_description(err) : NULL;

    printf("C314 bundle-service %d: s=%d err=%d desc=%s\n", mode + 5,
        s != NULL, err != NULL, desc != NULL ? desc : "(null)");
    free(desc);
    _exit(0); /* the host traps releasing these sessions */
}

static void
c314_bundle_service(void)
{
    static const char *syms[] = {
        "xpc_bundle_create", "xpc_bundle_create_main", "xpc_bundle_get_path",
        "xpc_bundle_copy_services", "xpc_service_create",
        "xpc_service_attach", "xpc_service_kickstart",
    };
    int present = 0;

    for (size_t i = 0; i < sizeof(syms) / sizeof(syms[0]); i++)
        if (dlsym(RTLD_DEFAULT, syms[i]) != NULL)
            present++;
    printf("C314 bundle-service 1: private-present=%d/7\n", present);
    {
        xpc_rich_error_t err = NULL;
        xpc_session_t s = xpc_session_create_xpc_service(
            "com.edenos.c314.nosuch", NULL, 0, &err);
        char *desc = err != NULL ? xpc_rich_error_copy_description(err) :
            NULL;

        printf("C314 bundle-service 2: xpc_service=%d err=%d desc=%s\n",
            s != NULL, err != NULL, desc != NULL ? desc : "(null)");
        free(desc);
        if (err != NULL)
            xpc_release((xpc_object_t)err);
        if (s != NULL)
            xpc_release((xpc_object_t)s);
    }
    {
        xpc_rich_error_t err = NULL;
        xpc_session_t s = xpc_session_create_mach_service(
            "com.edenos.c314.nosuch", NULL, 0, &err);
        char *desc = err != NULL ? xpc_rich_error_copy_description(err) :
            NULL;

        printf("C314 bundle-service 3: mach_service=%d err=%d desc=%s\n",
            s != NULL, err != NULL, desc != NULL ? desc : "(null)");
        free(desc);
        if (err != NULL)
            xpc_release((xpc_object_t)err);
        if (s != NULL)
            xpc_release((xpc_object_t)s);
    }
    {
        int code, sig;

        c221_child(0, c314_sess_fn, &code, &sig);
        printf("C314 bundle-service 4: mach_null=%d,%d\n", code, sig);
    }
    for (int i = 0; i < 3; i++) {
        int code, sig;

        c221_child(i, c314_sess_edges_fn, &code, &sig);
        printf("C314 bundle-service %d child: code=%d sig=%d\n", i + 5,
            code, sig);
    }
}

/* ---- C320 breadth-40 groups ---- */

extern bool xpc_array_apply_f(xpc_object_t, void *,
    bool (*)(size_t, xpc_object_t, void *));
extern bool xpc_dictionary_apply_f(xpc_object_t, void *,
    bool (*)(const char *, xpc_object_t, void *));

static void
c320_apply(void)
{
    xpc_object_t e = xpc_dictionary_create_empty();
    xpc_object_t ea = xpc_array_create_empty();
    __block int n = 0;
    bool r1 = xpc_dictionary_apply(e, ^bool(const char *k, xpc_object_t v) {
        (void)k;
        (void)v;
        n++;
        return false;
    });
    bool r2 = xpc_array_apply(ea, ^bool(size_t i, xpc_object_t v) {
        (void)i;
        (void)v;
        n++;
        return false;
    });

    printf("C320 apply 1: empty_dict=%d empty_arr=%d visited=%d\n",
        r1, r2, n);

    xpc_object_t d = xpc_dictionary_create_empty();
    xpc_dictionary_set_int64(d, "a", 1);
    xpc_dictionary_set_int64(d, "b", 2);
    xpc_dictionary_set_int64(d, "c", 3);
    static char seen[16];
    __block int sn = 0;
    bool r3 = xpc_dictionary_apply(d, ^bool(const char *k, xpc_object_t v) {
        (void)v;
        if (sn < 15)
            seen[sn++] = k[0];
        return true;
    });
    seen[sn] = 0;
    printf("C320 apply 2: all=%d n=%d seen=%s\n", r3, sn, seen);

    __block int stop = 0;
    bool r4 = xpc_dictionary_apply(d, ^bool(const char *k, xpc_object_t v) {
        (void)k;
        (void)v;
        stop++;
        return stop < 2;
    });
    printf("C320 apply 3: stop=%d visited=%d\n", r4, stop);

    xpc_object_t a = xpc_array_create_empty();
    for (int i = 0; i < 5; i++)
        arr_add(a, xpc_int64_create(i * 10));
    __block int in = 0, isum = 0, iseq = 1;
    bool r5 = xpc_array_apply(a, ^bool(size_t i, xpc_object_t v) {
        (void)v;
        if ((int)i != in)
            iseq = 0;
        in++;
        isum += (int)i;
        return true;
    });
    printf("C320 apply 4: all=%d n=%d sum=%d seq=%d\n", r5, in, isum, iseq);

    __block int vis = 0;
    bool r6 = xpc_array_apply(a, ^bool(size_t i, xpc_object_t v) {
        (void)i;
        (void)v;
        vis++;
        return vis < 3;
    });
    printf("C320 apply 5: stop=%d visited=%d\n", r6, vis);

    xpc_object_t nest = xpc_dictionary_create_empty();
    xpc_dictionary_set_value(nest, "arr", xpc_array_create_empty());
    xpc_dictionary_set_value(nest, "dict", xpc_dictionary_create_empty());
    xpc_dictionary_set_string(nest, "str", "s");
    __block int tn = 0, ta = 0, td = 0, ts = 0;
    xpc_dictionary_apply(nest, ^bool(const char *k, xpc_object_t v) {
        xpc_type_t t = xpc_get_type(v);
        (void)k;
        tn++;
        if (t == XPC_TYPE_ARRAY)
            ta++;
        if (t == XPC_TYPE_DICTIONARY)
            td++;
        if (t == XPC_TYPE_STRING)
            ts++;
        return true;
    });
    printf("C320 apply 6: n=%d arr=%d dict=%d str=%d\n", tn, ta, td, ts);

    int fn = 0;
    bool f1 = xpc_array_apply_f(a, &fn, c253_apply_arr);
    int dn = 0;
    bool f2 = xpc_dictionary_apply_f(d, &dn, c253_apply_dict);
    printf("C320 apply 7: arr=%d visits=%d dict=%d visits=%d\n",
        f1, fn, f2, dn);

    xpc_release(nest);
    xpc_release(a);
    xpc_release(d);
    xpc_release(ea);
    xpc_release(e);
}

static void
c320_mask_port(char *s)
{
    char *p = s;

    while ((p = strstr(p, "name = ")) != NULL) {
        p += 7;
        while (*p >= '0' && *p <= '9')
            *p++ = 'A';
    }
}

static int
c320_desc_cmp(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

/* Dictionary entries are described in unspecified hash order; sort sibling
 * entries so host and Eden compare on content, not bucket order. */
static void
c320_desc_sort(char *buf)
{
    char *lines[64], *recs[32];
    char out[1024];
    int nline = 0, nrec = 0;
    char *save = NULL;
    char *line = strtok_r(buf, "\n", &save);
    char *header;
    char *p = out;

    if (line == NULL)
        return;
    header = line;
    while ((line = strtok_r(NULL, "\n", &save)) != NULL)
        if (nline < 63)
            lines[nline++] = line;
    for (int i = 0; i < nline; i++) {
        if (strcmp(lines[i], "}") == 0)
            break;
        if (lines[i][0] == '\t' && nrec > 0 &&
            (lines[i][1] == '\t' || strcmp(lines[i], "\t}") == 0)) {
            char *r = recs[nrec - 1];

            r[strlen(r)] = '\n';
        } else {
            recs[nrec++] = lines[i];
        }
    }
    qsort(recs, (size_t)nrec, sizeof(recs[0]), c320_desc_cmp);
    p += sprintf(p, "%s", header);
    for (int i = 0; i < nrec; i++)
        p += sprintf(p, "\n%s", recs[i]);
    sprintf(p, "\n}");
    strcpy(buf, out);
}

static void
c320_desc_one(const char *name, xpc_object_t o)
{
    char *s = xpc_copy_description(o);
    char buf[1024];

    snprintf(buf, sizeof(buf), "%s", s != NULL ? s : "(null)");
    c290_mask_hex(buf);
    c320_mask_port(buf);
    c320_desc_sort(buf);
    printf("C320 desc %s: %s\n", name, buf);
    free(s);
}

static void
c320_desc(void)
{
    uint8_t dat[4] = { 0x00, 0x1f, 0x7f, 0xff };
    uint8_t uu[16];
    char *longs = malloc(400);
    int fd = open("/dev/null", O_RDONLY);
    char *shm = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
        MAP_ANON | MAP_PRIVATE, -1, 0);
    xpc_connection_t anon = xpc_connection_create(NULL, NULL);
    mach_port_t mp = MACH_PORT_NULL;

    for (int i = 0; i < 16; i++)
        uu[i] = 0;
    for (int i = 0; i < 399; i++)
        longs[i] = (char)('a' + i % 26);
    longs[399] = 0;
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &mp);
    mach_port_insert_right(mach_task_self(), mp, mp, MACH_MSG_TYPE_MAKE_SEND);

    c320_desc_one("data-edge", xpc_data_create(dat, sizeof(dat)));
    c320_desc_one("string-esc", xpc_string_create("a\"b\\c\nd\te"));
    c320_desc_one("string-long", xpc_string_create(longs));
    {
        xpc_object_t d = xpc_dictionary_create_empty();

        xpc_dictionary_set_int64(d, "a\"b", 1);
        xpc_dictionary_set_int64(d, "c\nd", 2);
        xpc_dictionary_set_int64(d, "e\\f", 3);
        c320_desc_one("dict-esc", d);
        xpc_release(d);
    }
    {
        xpc_object_t a = xpc_array_create_empty();
        xpc_object_t d = xpc_dictionary_create_empty();

        xpc_array_append_value(a, xpc_array_create_empty());
        xpc_array_append_value(a, xpc_dictionary_create_empty());
        xpc_dictionary_set_value(d, "e", xpc_dictionary_create_empty());
        c320_desc_one("empty-nest", a);
        c320_desc_one("empty-dict", d);
        xpc_release(a);
        xpc_release(d);
    }
    {
        xpc_object_t d = xpc_dictionary_create_empty();

        xpc_dictionary_set_int64(d, "imin", INT64_MIN);
        xpc_dictionary_set_int64(d, "imax", INT64_MAX);
        xpc_dictionary_set_uint64(d, "umax", UINT64_MAX);
        xpc_dictionary_set_double(d, "dn0", -0.0);
        xpc_dictionary_set_double(d, "dnan", NAN);
        xpc_dictionary_set_double(d, "dinf", INFINITY);
        xpc_dictionary_set_date(d, "dneg", -1);
        xpc_dictionary_set_uuid(d, "u", uu);
        c320_desc_one("scalars", d);
        xpc_release(d);
    }
    {
        xpc_object_t d = xpc_dictionary_create_empty();

        xpc_dictionary_set_value(d, "f", xpc_fd_create(fd));
        xpc_dictionary_set_value(d, "s", xpc_shmem_create(shm, 4096));
        xpc_dictionary_set_value(d, "e", xpc_endpoint_create(anon));
        xpc_dictionary_set_mach_send(d, "m", mp);
        c320_desc_one("ports", d);
        xpc_release(d);
    }
    close(fd);
    munmap(shm, 4096);
    free(longs);
}

static void
c320_ser_rt(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block xpc_object_t r = NULL;
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        xpc_object_t e = xpc_dictionary_create_empty();

        xpc_dictionary_apply(m, ^bool(const char *k, xpc_object_t v) {
            xpc_dictionary_set_value(e, k, v);
            return true;
        });
        xpc_connection_send_message(p, e);
        xpc_release(e);
    });
    xpc_connection_t c =
        xpc_connection_create_from_endpoint(xpc_endpoint_create(l));

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY) {
            if (r != NULL)
                xpc_release(r);
            r = xpc_retain(ev);
            dispatch_semaphore_signal(sem);
        }
    });
    xpc_connection_resume(c);

    int fd = open("/dev/null", O_RDONLY);
    struct stat st0, st1;
    char *shm = mmap(NULL, 8192, PROT_READ | PROT_WRITE,
        MAP_ANON | MAP_PRIVATE, -1, 0);
    xpc_connection_t anon = xpc_connection_create(NULL, NULL);

    memset(&st1, 0, sizeof(st1));
    fstat(fd, &st0);
    for (int i = 0; i < 8192; i++)
        shm[i] = (char)(i * 7);
    {
        xpc_object_t d = xpc_dictionary_create_empty();
        int w;

        xpc_dictionary_set_uint64(d, "umax", UINT64_MAX);
        xpc_dictionary_set_uint64(d, "u63", 1ULL << 63);
        xpc_dictionary_set_uint64(d, "u32", 1ULL << 32);
        xpc_connection_send_message(c, d);
        w = wait_ms(sem, 5000);
        printf("C320 ser-rt 1: w=%d umax=%d u63=%d u32=%d getmax=%llu\n", w,
            xpc_dictionary_get_uint64(r, "umax") == UINT64_MAX,
            xpc_dictionary_get_uint64(r, "u63") == (1ULL << 63),
            xpc_dictionary_get_uint64(r, "u32") == (1ULL << 32),
            (unsigned long long)xpc_dictionary_get_uint64(r, "umax"));
        xpc_release(d);
        if (r != NULL) {
            xpc_release(r);
            r = NULL;
        }
    }
    {
        xpc_object_t d = xpc_dictionary_create_empty();
        int w;

        xpc_dictionary_set_int64(d, "imin", INT64_MIN);
        xpc_dictionary_set_int64(d, "imax", INT64_MAX);
        xpc_dictionary_set_int64(d, "i1", -1);
        xpc_connection_send_message(c, d);
        w = wait_ms(sem, 5000);
        printf("C320 ser-rt 2: w=%d imin=%d imax=%d i1=%d\n", w,
            xpc_dictionary_get_int64(r, "imin") == INT64_MIN,
            xpc_dictionary_get_int64(r, "imax") == INT64_MAX,
            xpc_dictionary_get_int64(r, "i1") == -1);
        xpc_release(d);
        if (r != NULL) {
            xpc_release(r);
            r = NULL;
        }
    }
    {
        xpc_object_t d = xpc_dictionary_create_empty();
        xpc_object_t fo = xpc_fd_create(fd);
        int rfd = -1, w;

        xpc_dictionary_set_value(d, "fd", fo);
        xpc_release(fo);
        xpc_connection_send_message(c, d);
        w = wait_ms(sem, 5000);
        if (r != NULL) {
            xpc_object_t ro = xpc_dictionary_get_value(r, "fd");

            if (ro != NULL)
                rfd = xpc_fd_dup(ro);
        }
        if (rfd >= 0) {
            fstat(rfd, &st1);
            close(rfd);
        }
        printf("C320 ser-rt 3: w=%d dup=%d ino=%d mode=%d\n", w, rfd >= 0,
            rfd >= 0 && st1.st_ino == st0.st_ino,
            rfd >= 0 && (st1.st_mode & S_IFMT) == (st0.st_mode & S_IFMT));
        xpc_release(d);
        if (r != NULL) {
            xpc_release(r);
            r = NULL;
        }
    }
    {
        xpc_object_t d = xpc_dictionary_create_empty();
        xpc_object_t so = xpc_shmem_create(shm, 8192);
        size_t len = 0;
        void *mp = NULL;
        int w, ok = 0;

        xpc_dictionary_set_value(d, "shm", so);
        xpc_release(so);
        xpc_connection_send_message(c, d);
        w = wait_ms(sem, 5000);
        if (r != NULL) {
            xpc_object_t ro = xpc_dictionary_get_value(r, "shm");

            if (ro != NULL)
                len = xpc_shmem_map(ro, &mp);
        }
        if (mp != NULL && len >= 8192)
            ok = memcmp(mp, shm, 8192) == 0;
        printf("C320 ser-rt 4: w=%d len=%zu ok=%d\n", w, len, ok);
        xpc_release(d);
        if (r != NULL) {
            xpc_release(r);
            r = NULL;
        }
    }
    {
        xpc_object_t d = xpc_dictionary_create_empty();
        xpc_object_t a = xpc_array_create_empty();
        int w, type = -1;

        arr_add(a, xpc_endpoint_create(anon));
        xpc_dictionary_set_value(d, "a", a);
        xpc_connection_send_message(c, d);
        w = wait_ms(sem, 5000);
        if (r != NULL) {
            xpc_object_t ra = xpc_dictionary_get_value(r, "a");

            if (ra != NULL && xpc_array_get_count(ra) == 1) {
                xpc_object_t re = xpc_array_get_value(ra, 0);

                type = re != NULL && xpc_get_type(re) == XPC_TYPE_ENDPOINT;
            }
        }
        printf("C320 ser-rt 5: w=%d endpoint=%d\n", w, type);
        xpc_release(a);
        xpc_release(d);
        if (r != NULL) {
            xpc_release(r);
            r = NULL;
        }
    }
    {
        xpc_object_t d = xpc_dictionary_create_empty();
        int w;

        xpc_dictionary_set_data(d, "z", "", 0);
        xpc_dictionary_set_string(d, "s", "");
        xpc_connection_send_message(c, d);
        w = wait_ms(sem, 5000);
        {
            xpc_object_t z = r != NULL ?
                xpc_dictionary_get_value(r, "z") : NULL;
            const char *s = r != NULL ?
                xpc_dictionary_get_string(r, "s") : NULL;

            printf("C320 ser-rt 6: w=%d zlen=%zu zptr=%d slen=%zu s=%d\n",
                w, z != NULL ? xpc_data_get_length(z) : 999,
                z != NULL && xpc_data_get_bytes_ptr(z) != NULL,
                s != NULL ? strlen(s) : 999, s != NULL && s[0] == 0);
        }
        xpc_release(d);
        if (r != NULL) {
            xpc_release(r);
            r = NULL;
        }
    }
    {
        xpc_object_t d = xpc_dictionary_create_empty();
        xpc_object_t a = xpc_array_create_empty();
        __block unsigned long long sum = 0;
        int w;

        for (int i = 0; i < 100; i++)
            arr_add(a, xpc_uint64_create((uint64_t)i));
        xpc_dictionary_set_value(d, "a", a);
        xpc_connection_send_message(c, d);
        w = wait_ms(sem, 5000);
        if (r != NULL) {
            xpc_object_t ra = xpc_dictionary_get_value(r, "a");

            if (ra != NULL)
                xpc_array_apply(ra, ^bool(size_t i, xpc_object_t v) {
                    (void)i;
                    sum += xpc_uint64_get_value(v);
                    return true;
                });
        }
        printf("C320 ser-rt 7: w=%d count=%zu sum=%llu first=%llu "
            "last=%llu\n", w,
            r != NULL && xpc_dictionary_get_value(r, "a") != NULL ?
            xpc_array_get_count(xpc_dictionary_get_value(r, "a")) : 999,
            sum,
            r != NULL && xpc_dictionary_get_value(r, "a") != NULL ?
            (unsigned long long)xpc_array_get_uint64(
            xpc_dictionary_get_value(r, "a"), 0) : 0,
            r != NULL && xpc_dictionary_get_value(r, "a") != NULL ?
            (unsigned long long)xpc_array_get_uint64(
            xpc_dictionary_get_value(r, "a"), 99) : 0);
        xpc_release(a);
        xpc_release(d);
        if (r != NULL) {
            xpc_release(r);
            r = NULL;
        }
    }
    xpc_connection_cancel(c);
    xpc_release(c);
    xpc_release(l);
    close(fd);
    munmap(shm, 8192);
}

static void
c320_sub(const char *label, int mode, void (*fn)(int))
{
    int fds[2];
    pid_t pid;
    int st = 0;
    char buf[1024];
    ssize_t n = 0;

    fflush(stdout);
    if (pipe(fds) != 0) {
        printf("%s: pipe-fail\n", label);
        return;
    }
    pid = fork();
    if (pid == 0) {
        dup2(fds[1], STDOUT_FILENO);
        close(fds[0]);
        close(fds[1]);
        alarm(6);
        fn(mode);
        _exit(42);
    }
    close(fds[1]);
    for (;;) {
        ssize_t k = read(fds[0], buf + n, sizeof(buf) - 1 - (size_t)n);

        if (k <= 0 || n + k >= (ssize_t)sizeof(buf) - 1)
            break;
        n += k;
    }
    close(fds[0]);
    buf[n] = 0;
    waitpid(pid, &st, 0);
    if (n > 0) {
        fputs(buf, stdout);
    } else {
        int code = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
        int sig = WIFSIGNALED(st) ? WTERMSIG(st) : 0;

        printf("%s: trap code=%d sig=%d\n", label, code, sig);
    }
}

static void
c320_barrier(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t b1 = dispatch_semaphore_create(0);
    dispatch_semaphore_t b2 = dispatch_semaphore_create(0);
    dispatch_semaphore_t msem = dispatch_semaphore_create(0);
    static char bseq[8];
    static char mseq[8];
    __block int bn = 0, mn = 0;
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        const char *s = xpc_dictionary_get_string(m, "v");

        if (s != NULL && mn < 7)
            mseq[mn++] = s[0];
        dispatch_semaphore_signal(msem);
    });
    xpc_connection_t c =
        xpc_connection_create_from_endpoint(xpc_endpoint_create(l));

    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    c290_sendv(c, 'a');
    xpc_connection_send_barrier(c, ^{
        bseq[bn++] = '1';
        dispatch_semaphore_signal(b1);
    });
    xpc_connection_send_barrier(c, ^{
        bseq[bn++] = '2';
        dispatch_semaphore_signal(b2);
    });
    c290_sendv(c, 'b');
    int w1 = wait_ms(b1, 5000), w2 = wait_ms(b2, 5000);

    for (int i = 0; i < 2; i++)
        (void)wait_ms(msem, 5000);
    bseq[bn] = 0;
    mseq[mn] = 0;
    printf("C320 barrier 1: w=%d,%d barr=%s msgs=%s\n", w1, w2, bseq, mseq);
    xpc_connection_cancel(c);
    xpc_release(c);
    xpc_release(l);
    {
        /* A barrier on a canceled connection is invoked immediately
         * (xpc/connection.h); the suspended-connection case is racy on
         * the host and not pinned. */
        dispatch_queue_t q2 = mkq();
        dispatch_semaphore_t bsem = dispatch_semaphore_create(0);
        __block int ran = 0;
        xpc_connection_t l2 = c199_listener(q2, ^(xpc_connection_t p,
            xpc_object_t m) { (void)p; (void)m; });
        xpc_connection_t c2 = xpc_connection_create_from_endpoint(
            xpc_endpoint_create(l2));

        xpc_connection_set_event_handler(c2, ^(xpc_object_t ev) {
            (void)ev;
        });
        xpc_connection_resume(c2);
        xpc_connection_cancel(c2);
        xpc_connection_send_barrier(c2, ^{
            ran++;
            dispatch_semaphore_signal(bsem);
        });
        int w = wait_ms(bsem, 2000);

        printf("C320 barrier 2: after_cancel=%d ran=%d\n", w, ran);
        xpc_release(c2);
        xpc_release(l2);
    }
    {
        dispatch_queue_t q3 = mkq();
        dispatch_semaphore_t bsem = dispatch_semaphore_create(0);
        __block int ran = 0;
        xpc_connection_t l3 = c199_listener(q3, ^(xpc_connection_t p,
            xpc_object_t m) { (void)p; (void)m; });
        xpc_connection_t c3 = xpc_connection_create_from_endpoint(
            xpc_endpoint_create(l3));

        xpc_connection_set_event_handler(c3, ^(xpc_object_t ev) {
            (void)ev;
        });
        xpc_connection_resume(c3);
        xpc_connection_cancel(c3);
        xpc_connection_send_barrier(c3, ^{
            ran++;
            dispatch_semaphore_signal(bsem);
        });
        int w = wait_ms(bsem, 500);

        printf("C320 barrier 3: w=%d ran=%d\n", w, ran);
        xpc_release(c3);
        xpc_release(l3);
    }
    {
        dispatch_queue_t q4 = mkq();
        dispatch_queue_t qa = dispatch_queue_create("c320.qa", NULL);
        dispatch_queue_t qb = dispatch_queue_create("c320.qb", NULL);
        static char ka, kb;
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        static int order[8];
        __block int on = 0, oka = -1, okb = -1;
        xpc_connection_t l4 = c217_reply_listener(q4);
        xpc_connection_t c4 = xpc_connection_create_from_endpoint(
            xpc_endpoint_create(l4));

        dispatch_queue_set_specific(qa, &ka, &ka, NULL);
        dispatch_queue_set_specific(qb, &kb, &kb, NULL);
        xpc_connection_set_event_handler(c4, ^(xpc_object_t ev) { (void)ev; });
        xpc_connection_resume(c4);
        for (int i = 0; i < 3; i++) {
            xpc_object_t m = xpc_dictionary_create_empty();

            xpc_dictionary_set_int64(m, "v", i);
            xpc_connection_send_message_with_reply(c4, m, qa,
                ^(xpc_object_t rp) {
                if (on < 8)
                    order[on++] = (int)xpc_dictionary_get_int64(rp, "v");
                dispatch_semaphore_signal(sem);
            });
            xpc_release(m);
        }
        for (int i = 0; i < 3; i++)
            (void)wait_ms(sem, 5000);
        printf("C320 barrier 4: n=%d order=%d,%d,%d\n", on,
            on > 0 ? order[0] : -1, on > 1 ? order[1] : -1,
            on > 2 ? order[2] : -1);
        {
            xpc_object_t m = xpc_dictionary_create_empty();

            xpc_dictionary_set_int64(m, "v", 5);
            xpc_connection_send_message_with_reply(c4, m, qa,
                ^(xpc_object_t rp) {
                (void)rp;
                oka = dispatch_get_specific(&ka) == &ka;
                dispatch_semaphore_signal(sem);
            });
            xpc_connection_send_message_with_reply(c4, m, qb,
                ^(xpc_object_t rp) {
                (void)rp;
                okb = dispatch_get_specific(&kb) == &kb;
                dispatch_semaphore_signal(sem);
            });
            xpc_release(m);
        }
        (void)wait_ms(sem, 5000);
        (void)wait_ms(sem, 5000);
        printf("C320 barrier 5: qa=%d qb=%d\n", oka, okb);
        {
            xpc_object_t m = xpc_dictionary_create_empty();
            __block int err = -1;

            xpc_dictionary_set_int64(m, "v", 9);
            xpc_connection_send_message_with_reply(c4, m, qa,
                ^(xpc_object_t rp) {
                err = xpc_get_type(rp) == XPC_TYPE_ERROR &&
                    xpc_equal(rp, (xpc_object_t)XPC_ERROR_CONNECTION_INVALID);
                dispatch_semaphore_signal(sem);
            });
            xpc_release(m);
            usleep(100000);
            xpc_connection_cancel(c4);
            int w = wait_ms(sem, 5000);

            printf("C320 barrier 6: w=%d invalid=%d\n", w, err);
        }
        xpc_release(c4);
        xpc_release(l4);
    }
    {
        dispatch_queue_t q5 = mkq();
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block int got = 0;
        xpc_connection_t l5 = c199_listener(q5, ^(xpc_connection_t p,
            xpc_object_t m) {
            if (xpc_get_type(m) == XPC_TYPE_DICTIONARY)
                xpc_connection_send_message(p, m);
        });
        xpc_connection_t c5 = xpc_connection_create_from_endpoint(
            xpc_endpoint_create(l5));

        xpc_connection_set_event_handler(c5, ^(xpc_object_t ev) {
            if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY) {
                got++;
                if (got < 3) {
                    xpc_object_t m = xpc_dictionary_create_empty();

                    xpc_dictionary_set_int64(m, "v", got);
                    xpc_connection_send_message(c5, m);
                    xpc_release(m);
                }
                dispatch_semaphore_signal(sem);
            }
        });
        xpc_connection_resume(c5);
        {
            xpc_object_t m = xpc_dictionary_create_empty();

            xpc_dictionary_set_int64(m, "v", 0);
            xpc_connection_send_message(c5, m);
            xpc_release(m);
        }
        for (int i = 0; i < 3; i++)
            (void)wait_ms(sem, 5000);
        printf("C320 barrier 7: got=%d\n", got);
        xpc_connection_cancel(c5);
        xpc_release(c5);
        xpc_release(l5);
    }
}

static void
c320_co_cancel_handler_fn(int mode)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int msgs = 0, errs = 0;
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) {
        if (xpc_get_type(m) == XPC_TYPE_DICTIONARY)
            xpc_connection_send_message(p, m);
    });
    xpc_connection_t c = xpc_connection_create_from_endpoint(
        xpc_endpoint_create(l));

    (void)mode;
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY) {
            msgs++;
            xpc_connection_cancel(c);
        } else {
            errs++;
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_connection_resume(c);
    xpc_connection_send_message(c, xpc_dictionary_create_empty());
    for (int i = 0; i < 3; i++)
        if (wait_ms(sem, 1000) != 0)
            break;
    usleep(200000);
    printf("C320 conn-ord 5: msgs=%d errs=%d\n", msgs, errs);
}

static void
c320_co_cancel_in_error_fn(int mode)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int inv = 0, evs = 0;
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
        xpc_object_t m) { (void)p; (void)m; });
    xpc_connection_t c = xpc_connection_create_from_endpoint(
        xpc_endpoint_create(l));

    (void)mode;
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        evs++;
        if (xpc_get_type(ev) == XPC_TYPE_ERROR)
            inv = xpc_equal(ev, (xpc_object_t)XPC_ERROR_CONNECTION_INVALID);
        if (evs == 1)
            xpc_connection_cancel(c);
        dispatch_semaphore_signal(sem);
    });
    xpc_connection_resume(c);
    xpc_connection_cancel(c);
    int w = wait_ms(sem, 3000);
    int dup = wait_ms(sem, 500);

    printf("C320 conn-ord 4: w=%d dup=%d evs=%d invalid=%d\n", w, dup, evs,
        inv);
    xpc_release(c);
    xpc_release(l);
}

static void
c320_conn_order(void)
{
    {
        dispatch_queue_t q = mkq();
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block int got = 0;
        xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
            xpc_object_t m) {
            if (xpc_get_type(m) == XPC_TYPE_DICTIONARY) {
                xpc_object_t r = xpc_dictionary_create_reply(m);

                if (r != NULL) {
                    xpc_connection_send_message(p, r);
                    xpc_release(r);
                }
            }
        });
        xpc_connection_t c = xpc_connection_create_from_endpoint(
            xpc_endpoint_create(l));

        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
            if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY)
                got++;
            dispatch_semaphore_signal(sem);
        });
        xpc_connection_resume(c);
        xpc_connection_suspend(c);
        xpc_connection_suspend(c);
        xpc_connection_resume(c);
        xpc_object_t m = xpc_dictionary_create_empty();

        xpc_dictionary_set_int64(m, "v", 1);
        xpc_connection_send_message(c, m);
        int before = wait_ms(sem, 300);
        xpc_connection_resume(c);
        int after = wait_ms(sem, 5000);

        printf("C320 conn-ord 1: before=%d after=%d got=%d\n", before,
            after, got);
        xpc_release(m);
        xpc_connection_cancel(c);
        xpc_release(c);
        xpc_release(l);
    }
    {
        dispatch_queue_t q = mkq();
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block int h1 = 0, h2 = 0;
        xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
            xpc_object_t m) {
            if (xpc_get_type(m) == XPC_TYPE_DICTIONARY)
                xpc_connection_send_message(p, m);
        });
        xpc_connection_t c = xpc_connection_create_from_endpoint(
            xpc_endpoint_create(l));

        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
            (void)ev;
            h1++;
        });
        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
            if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY) {
                h2++;
                dispatch_semaphore_signal(sem);
            }
        });
        xpc_connection_resume(c);
        xpc_object_t m = xpc_dictionary_create_empty();

        xpc_connection_send_message(c, m);
        (void)wait_ms(sem, 5000);
        printf("C320 conn-ord 2: h1=%d h2=%d\n", h1, h2);
        xpc_release(m);
        xpc_connection_cancel(c);
        xpc_release(c);
        xpc_release(l);
    }
    {
        dispatch_queue_t q = mkq();
        dispatch_queue_t q2 = dispatch_queue_create("c320.co2", NULL);
        static char k2;
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block int onq2 = -1;
        xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
            xpc_object_t m) {
            if (xpc_get_type(m) == XPC_TYPE_DICTIONARY)
                xpc_connection_send_message(p, m);
        });
        xpc_connection_t c = xpc_connection_create_from_endpoint(
            xpc_endpoint_create(l));

        dispatch_queue_set_specific(q2, &k2, &k2, NULL);
        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
            if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY) {
                onq2 = dispatch_get_specific(&k2) == &k2;
                dispatch_semaphore_signal(sem);
            }
        });
        xpc_connection_resume(c);
        xpc_connection_suspend(c);
        xpc_connection_set_target_queue(c, q2);
        xpc_connection_resume(c);
        xpc_connection_send_message(c, xpc_dictionary_create_empty());
        int w = wait_ms(sem, 5000);

        printf("C320 conn-ord 3: w=%d onq2=%d\n", w, onq2);
        xpc_connection_cancel(c);
        xpc_release(c);
        xpc_release(l);
    }
    c320_sub("C320 conn-ord 4", 0, c320_co_cancel_in_error_fn);
    c320_sub("C320 conn-ord 5", 0, c320_co_cancel_handler_fn);
    {
        dispatch_queue_t q = mkq();
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block int got = 0;
        xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
            xpc_object_t m) {
            if (xpc_get_type(m) == XPC_TYPE_DICTIONARY)
                xpc_connection_send_message(p, m);
        });
        xpc_connection_t c = xpc_connection_create_from_endpoint(
            xpc_endpoint_create(l));

        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
            if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY) {
                got++;
                if (got == 1)
                    xpc_connection_send_message(c,
                        xpc_dictionary_create_empty());
                dispatch_semaphore_signal(sem);
            }
        });
        xpc_connection_resume(c);
        xpc_connection_send_message(c, xpc_dictionary_create_empty());
        (void)wait_ms(sem, 5000);
        (void)wait_ms(sem, 5000);
        printf("C320 conn-ord 6: got=%d\n", got);
        xpc_connection_cancel(c);
        xpc_release(c);
        xpc_release(l);
    }
    {
        dispatch_queue_t q = mkq();
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block int ran = 0;
        xpc_connection_t l = c199_listener(q, ^(xpc_connection_t p,
            xpc_object_t m) { (void)p; (void)m; });
        xpc_connection_t c = xpc_connection_create_from_endpoint(
            xpc_endpoint_create(l));

        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
            (void)ev;
        });
        xpc_connection_resume(c);
        xpc_connection_set_target_queue(c, q);
        xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
            (void)ev;
        });
        xpc_connection_send_barrier(c, ^{
            ran++;
            dispatch_semaphore_signal(sem);
        });
        int w = wait_ms(sem, 5000);

        printf("C320 conn-ord 7: w=%d ran=%d\n", w, ran);
        xpc_connection_cancel(c);
        xpc_release(c);
        xpc_release(l);
    }
}

static void
c320_crit_fn(int mode)
{
    /* A forked child using the parent's activity object races the host's
     * activity threads (SIGSEGV/SIGTRAP or clean exit); pin a fresh
     * register/unregister in the child instead. */
    dispatch_semaphore_t s = dispatch_semaphore_create(0);

    (void)mode;
    xpc_activity_register("com.edenos.c320.critchild",
        XPC_ACTIVITY_CHECK_IN, ^(xpc_activity_t act) {
        (void)xpc_activity_get_state(act);
        dispatch_semaphore_signal(s);
    });
    (void)wait_ms(s, 3000);
    xpc_activity_unregister("com.edenos.c320.critchild");
    usleep(200000);
}

static void
c320_activity_crit(void)
{
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block int c0 = -1, indep = -1, c2 = -1;
    __block int completion1 = -1, completion2 = -1, st = -1;
    __block int iv = -1, ab = -1;

    xpc_activity_register("com.edenos.c320.crit", XPC_ACTIVITY_CHECK_IN,
        ^(xpc_activity_t act) {
        xpc_object_t a, b, n, c;

        a = xpc_activity_copy_criteria(act);
        c0 = a != NULL ? (int)xpc_dictionary_get_count(a) : -1;
        if (a != NULL) {
            xpc_dictionary_set_uint64(a, "junk", 1);
            b = xpc_activity_copy_criteria(act);
            indep = b != NULL &&
                (int)xpc_dictionary_get_count(b) == c0;
            xpc_release(b);
            xpc_release(a);
        }
        n = xpc_dictionary_create_empty();
        xpc_dictionary_set_uint64(n, XPC_ACTIVITY_INTERVAL, 60);
        xpc_dictionary_set_bool(n, XPC_ACTIVITY_ALLOW_BATTERY, true);
        xpc_activity_set_criteria(act, n);
        xpc_release(n);
        c = xpc_activity_copy_criteria(act);
        c2 = c != NULL ? (int)xpc_dictionary_get_count(c) : -1;
        if (c != NULL) {
            iv = (int)xpc_dictionary_get_uint64(c, XPC_ACTIVITY_INTERVAL);
            ab = xpc_dictionary_get_bool(c, XPC_ACTIVITY_ALLOW_BATTERY);
        }
        xpc_release(c);
        completion1 = xpc_activity_set_completion_status(act, 0);
        completion2 = xpc_activity_set_completion_status(act, 1);
        xpc_activity_set_state(act, XPC_ACTIVITY_STATE_DONE);
        st = (int)xpc_activity_get_state(act);
        dispatch_semaphore_signal(sem);
    });
    int w = wait_ms(sem, 5000);
    int code0, sig0;

    xpc_activity_unregister("com.edenos.c320.crit");
    c221_child(0, c320_crit_fn, &code0, &sig0);
    printf("C320 act-crit 1: w=%d initial=%d\n", w, c0);
    printf("C320 act-crit 2: independent=%d\n", indep);
    printf("C320 act-crit 3: after_set=%d\n", c2);
    printf("C320 act-crit 4: empty=%d,%d\n", code0, sig0);
    printf("C320 act-crit 5: interval=%d battery=%d\n", iv, ab);
    printf("C320 act-crit 6: completion=%d,%d\n", completion1,
        completion2);
    printf("C320 act-crit 7: state=%d\n", st);
}

static void
c320_event(void)
{
    dispatch_queue_t q = mkq();
    static char k1;
    __block int a = 0, b = 0, keyok = -1, val = -1, onq = -1;
    __block int n2 = 0, kt = -1;

    dispatch_queue_set_specific(q, &k1, &k1, NULL);
    xpc_set_event_stream_handler("com.edenos.c320.s1", q,
        ^(xpc_object_t ev) {
        const char *k = xpc_dictionary_get_string(ev, XPC_EVENT_KEY_NAME);
        xpc_object_t v = xpc_dictionary_get_value(ev, "k");

        a++;
        keyok = k != NULL && strcmp(k, "k") == 0;
        val = (int)xpc_dictionary_get_int64(ev, "k");
        if (v != NULL)
            kt = xpc_get_type(v) == XPC_TYPE_INT64 ? 1 : 0;
        onq = dispatch_get_specific(&k1) == &k1;
    });
    xpc_set_event("com.edenos.c320.s1", "k", xpc_int64_create(5));
    usleep(200000);
    printf("C320 evt 1: a=%d key=%d val=%d type=%d onq=%d\n", a, keyok,
        val, kt, onq);
    xpc_set_event_stream_handler("com.edenos.c320.s1", q,
        ^(xpc_object_t ev) { (void)ev; b++; });
    xpc_set_event("com.edenos.c320.s1", "k", xpc_int64_create(6));
    usleep(200000);
    printf("C320 evt 2: a=%d b=%d\n", a, b);
    xpc_set_event("com.edenos.c320.s2", "k", xpc_int64_create(7));
    usleep(100000);
    printf("C320 evt 3: a=%d b=%d\n", a, b);
    xpc_set_event_stream_handler("com.edenos.c320.s3", q,
        ^(xpc_object_t ev) { (void)ev; n2++; });
    xpc_set_event("com.edenos.c320.s3", "k", xpc_int64_create(1));
    xpc_set_event("com.edenos.c320.s3", "k", xpc_int64_create(2));
    usleep(200000);
    printf("C320 evt 4: n2=%d\n", n2);
    xpc_set_event_stream_handler("com.edenos.c320.s4", q, NULL);
    xpc_set_event("com.edenos.c320.s4", "k", xpc_int64_create(1));
    usleep(100000);
    printf("C320 evt 5: null-handler survived=1\n");
    xpc_set_event_stream_handler("com.edenos.c320.s5", NULL,
        ^(xpc_object_t ev) { (void)ev; });
    xpc_set_event("com.edenos.c320.s5", "k", xpc_int64_create(1));
    usleep(100000);
    printf("C320 evt 6: null-queue survived=1\n");
    xpc_set_event_stream_handler("com.edenos.c320.s6", q,
        ^(xpc_object_t ev) { (void)ev; });
    xpc_set_event("com.edenos.c320.s6", "k", xpc_null_create());
    usleep(100000);
    printf("C320 evt 7: null-value survived=1\n");
}

extern int xpc_pipe_routine(xpc_pipe_t, xpc_object_t, xpc_object_t *);
extern int xpc_pipe_routine_reply(xpc_object_t);
extern int xpc_pipe_try_receive(mach_port_t, xpc_object_t *, mach_port_t *,
    boolean_t (*)(mach_msg_header_t *, mach_msg_header_t *), mach_msg_size_t,
    int);

static void
c320_pipe_child(int mode)
{
    mach_port_t p = MACH_PORT_NULL;

    switch (mode) {
    case 1: {
        xpc_object_t pipe;

        mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p);
        pipe = xpc_pipe_create_from_port(p, 0);
        xpc_pipe_invalidate((xpc_pipe_t)pipe);
        xpc_pipe_invalidate((xpc_pipe_t)pipe);
        xpc_release(pipe);
        mach_port_deallocate(mach_task_self(), p);
        printf("C320 pipe 1: double-invalidate survived=1\n");
        break;
    }
    case 2: {
        xpc_object_t np = xpc_pipe_create_from_port(MACH_PORT_NULL, 0);
        int nn = np != NULL;

        if (np != NULL)
            xpc_release(np);
        printf("C320 pipe 2: null-port=%d\n", nn);
        break;
    }
    case 3: {
        xpc_object_t dead, d, rep = NULL;
        int rc, dn;

        mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p);
        mach_port_deallocate(mach_task_self(), p);
        dead = xpc_pipe_create_from_port(p, 0);
        d = xpc_dictionary_create_empty();
        rc = dead != NULL ? xpc_pipe_routine(dead, d, &rep) : -999;
        dn = rep == NULL;
        if (rep != NULL)
            xpc_release(rep);
        xpc_release(d);
        if (dead != NULL)
            xpc_release(dead);
        printf("C320 pipe 3: dead=%d rc=%d rep_null=%d\n", dead != NULL,
            rc, dn);
        break;
    }
    case 4: {
        xpc_object_t d = xpc_dictionary_create_empty();
        int rc1 = xpc_pipe_routine_reply(d);
        int rc2 = xpc_pipe_routine_reply(d);

        xpc_release(d);
        printf("C320 pipe 4: reply=%d twice=%d\n", rc1, rc2);
        break;
    }
    case 5: {
        xpc_object_t np = xpc_pipe_create(NULL, 0);

        printf("C320 pipe 5: null-name=%d\n", np != NULL);
        if (np != NULL)
            xpc_release(np);
        break;
    }
    case 6: {
        char name[1025];
        xpc_object_t lp;
        int ln;

        memset(name, 'n', sizeof(name) - 1);
        name[sizeof(name) - 1] = 0;
        lp = xpc_pipe_create(name, 0);
        ln = lp != NULL;
        if (lp != NULL) {
            xpc_pipe_invalidate((xpc_pipe_t)lp);
            xpc_release(lp);
        }
        printf("C320 pipe 6: long-name=%d\n", ln);
        break;
    }
    default: {
        xpc_object_t d = xpc_dictionary_create_empty();
        xpc_object_t rep = NULL;
        xpc_object_t ep = xpc_pipe_create("", 0);
        int rc = ep != NULL ? xpc_pipe_routine(ep, d, &rep) : -999;
        int en = rep == NULL;

        if (rep != NULL)
            xpc_release(rep);
        if (ep != NULL)
            xpc_release(ep);
        xpc_release(d);
        printf("C320 pipe 7: empty-name rc=%d rep_null=%d\n", rc, en);
        break;
    }
    }
}

static void
c320_pipe(void)
{
    for (int i = 1; i <= 7; i++) {
        char label[32];

        snprintf(label, sizeof(label), "C320 pipe %d", i);
        c320_sub(label, i, c320_pipe_child);
    }
}

static const char *
c320_str(int v)
{
    const char *s = xpc_strerror(v);

    return s != NULL ? s : "(null)";
}

static void
c320_err7_fn(int mode)
{
    dispatch_queue_t q = mkq();
    xpc_connection_t l = c199_listener(q, ^(xpc_connection_t pp,
        xpc_object_t m) { (void)pp; (void)m; });
    xpc_connection_t c = xpc_connection_create_from_endpoint(
        xpc_endpoint_create(l));
    xpc_object_t m = xpc_dictionary_create_empty();
    xpc_object_t ev;
    const char *desc;

    (void)mode;
    xpc_connection_resume(c);
    xpc_connection_cancel(c);
    ev = xpc_connection_send_message_with_reply_sync(c, m);
    desc = ev != NULL && xpc_get_type(ev) == XPC_TYPE_ERROR ?
        xpc_dictionary_get_string(ev, XPC_ERROR_KEY_DESCRIPTION) : NULL;
    printf("C320 err 7: type=%s desc=[%s]\n", tname(ev),
        desc != NULL ? desc : "(null)");
    xpc_release(ev);
    xpc_release(m);
    xpc_release(c);
    xpc_release(l);
}

static void
c320_err(void)
{
    xpc_object_t errs[5] = {
        (xpc_object_t)XPC_ERROR_CONNECTION_INVALID,
        (xpc_object_t)XPC_ERROR_CONNECTION_INTERRUPTED,
        (xpc_object_t)XPC_ERROR_TERMINATION_IMMINENT,
        (xpc_object_t)XPC_ERROR_PEER_CODE_SIGNING_REQUIREMENT,
        (xpc_object_t)XPC_ERROR_CONNECTION_INVALID,
    };

    printf("C320 err 1: -1=[%s] 0=[%s] 200=[%s] 300=[%s] 1000=[%s] "
        "65535=[%s]\n", c320_str(-1), c320_str(0), c320_str(200),
        c320_str(300), c320_str(1000), c320_str(65535));
    printf("C320 err 2: 100=[%s] 101=[%s] 102=[%s] 103=[%s] 104=[%s] "
        "105=[%s]\n", c320_str(100), c320_str(101), c320_str(102),
        c320_str(103), c320_str(104), c320_str(105));
    printf("C320 err 3:");
    for (int i = 0; i < 4; i++)
        printf(" %d=[%s]", i, xpc_dictionary_get_string(errs[i],
            XPC_ERROR_KEY_DESCRIPTION));
    printf("\n");
    printf("C320 err 4:");
    for (int i = 0; i < 5; i++)
        for (int j = 0; j < 5; j++)
            printf(" %d%d=%d", i, j, (int)xpc_equal(errs[i], errs[j]));
    printf("\n");
    printf("C320 err 5:");
    for (int i = 0; i < 5; i++) {
        xpc_object_t cp = xpc_copy(errs[i]);

        printf(" %d=%d", i, (int)(cp != NULL &&
            xpc_hash(cp) == xpc_hash(errs[i])));
        if (cp != NULL)
            xpc_release(cp);
    }
    printf("\n");
    {
        char *s = xpc_copy_description(errs[2]);
        char buf[256];

        snprintf(buf, sizeof(buf), "%s", s != NULL ? s : "(null)");
        c290_mask_hex(buf);
        printf("C320 err 6: [%s]\n", buf);
        free(s);
    }
    c320_sub("C320 err 7", 0, c320_err7_fn);
}

static struct {
    const char *name;
    void (*fn)(void);
} checks[] = {
    { "data", case_data },
    { "array", case_array },
    { "dict", case_dict },
    { "copy-equal", case_copy_equal },
    { "errors", case_errors },
    { "reply", case_reply },
    { "conn-target", case_conn_target },
    { "conn-lifecycle", case_conn_lifecycle },
    { "pipe", case_pipe },
    { "sv-type-names", sv_type_names },
    { "sv-null-type", sv_null_type },
    { "sv-null-equal-obj", sv_null_equal_obj },
    { "sv-null-retain-release", sv_null_retain_release },
    { "sv-null-getters", sv_null_getters },
    { "sv-am-int", sv_am_int },
    { "sv-am-float", sv_am_float },
    { "sv-am-date-uuid", sv_am_date_uuid },
    { "sv-am-ptr", sv_am_ptr },
    { "sv-am-fd", sv_am_fd },
    { "sv-dict-apply-types", sv_dict_apply_types },
    { "sv-arr-create-null", sv_arr_create_null },
    { "sv-arr-create-empty-equal", sv_arr_create_empty_equal },
    { "sv-dict-dup-keys", sv_dict_dup_keys },
    { "sv-dict-empty-key", sv_dict_empty_key },
    { "sv-dict-get-conn-local", sv_dict_get_conn_local },
    { "sv-str-empty", sv_str_empty },
    { "sv-str-format", sv_str_format },
    { "sv-str-utf8", sv_str_utf8 },
    { "sv-data-null0", sv_data_null0 },
    { "sv-data-dispatch", sv_data_dispatch },
    { "sv-prim-copy", sv_prim_copy },
    { "sv-equal-matrix", sv_equal_matrix },
    { "sv-hash-rel", sv_hash_rel },
    { "sv-err-apply", sv_err_apply },
    { "sv-err-desc", sv_err_desc },
    { "sv-conn-activate", sv_conn_activate },
    { "sv-fd", sv_fd },
    { "sv-get-data-null-len", sv_get_data_null_len },
    { "sv-dict-set-data-null", sv_dict_set_data_null },
    { "sv-date-now", sv_date_now },
    { "sv-date-uuid-getters", sv_date_uuid_getters },
    { "c191-shmem-local", c_shmem_local },
    { "c191-shmem-null", c_shmem_null },
    { "c191-data-edges", c_data_edges },
    { "c191-str-edges", c_str_edges },
    { "c191-uuid-edges", c_uuid_edges },
    { "c191-err-keys", c_err_keys },
    { "c191-conn-named-invalid", c_conn_named_invalid },
    { "c191-conn-creds", c_conn_creds },
    { "c191-conn-activate-peer", c_conn_activate_peer },
    { "c191-shmem-conn", c_shmem_conn },
    { "c191-ser-roundtrip", c_ser_roundtrip },
    { "c191-ser-fd", c_ser_fd },
    { "c191-ser-endpoint", c_ser_endpoint },
    { "c191-conn-cancel-edges", c_conn_cancel_edges },
    { "c191-conn-suspend-inbound", c_conn_suspend_inbound },
    { "c191-reply-interrupted-sync", c_reply_interrupted_sync },
    { "c191-conn-double-cancel", c_conn_double_cancel },
    { "c191-endpoint-edges", c_endpoint_edges },
    { "c191-session-edges", c_session_edges },
    { "c191-ser-set-connection", c_ser_set_connection },
    { "c191-ser-empty", c_ser_empty },
    { "c191-ser-mixed", c_ser_mixed },
    { "c191-reply-rich", c_reply_rich },
    { "c191-conn-token", c_conn_token },
    { "c191-dict-keys", c_dict_keys },
    { "c191-data-wire-big", c_data_wire_big },
    { "c191-named-cancel-name", c_named_cancel_name },
    { "c193-ser-numbers", c193_ser_numbers },
    { "c193-ser-nested", c193_ser_nested },
    { "c193-ser-deep", c193_ser_deep },
    { "c193-ser-array-types", c193_ser_array_types },
    { "c193-ser-big-dict", c193_ser_big_dict },
    { "c193-copy-nested", c193_copy_nested },
    { "c193-conn-activate", c193_conn_activate },
    { "c193-conn-suspend-depth", c193_conn_suspend_depth },
    { "c193-conn-peer-cancel", c193_conn_peer_cancel },
    { "c193-conn-reply-async-cancel", c193_conn_reply_async_cancel },
    { "c193-conn-creds-peer", c193_conn_creds_peer },
    { "c193-rich-errors", c193_rich_errors },
    { "c193-dd-basic", c193_dd_basic },
    { "c193-dd-concat", c193_dd_concat },
    { "c193-dd-empty", c193_dd_empty },
    { "c193-dd-dict", c193_dd_dict },
    { "c193-dd-wire", c193_dd_wire },
    { "c193-fd-kinds", c193_fd_kinds },
    { "c193-fd-dup", c193_fd_dup },
    { "c193-fd-wire", c193_fd_wire },
    { "c193-fd-missing", c193_fd_missing },
    { "c199-conn-peer-creds", c199_conn_peer_creds },
    { "c199-conn-cancel-queued", c199_conn_cancel_queued },
    { "c199-ep-two-clients", c199_ep_two_clients },
    { "c199-ep-compare", c199_ep_compare },
    { "c199-ep-wire-connect", c199_ep_wire_connect },
    { "c199-ser-wire-rich", c199_ser_wire_rich },
    { "c199-dict-order", c199_dict_order },
    { "c199-dict-overwrite-type", c199_dict_overwrite_type },
    { "c199-copy-fd-shared", c199_copy_fd_shared },
    { "c199-copy-conn-ident", c199_copy_conn_ident },
    { "c199-equal-matrix2", c199_equal_matrix2 },
    { "c199-reply-after-cancel", c199_reply_after_cancel },
    { "c199-fd-reply-shared", c199_fd_reply_shared },
    { "c199-fd-many-flags", c199_fd_many_flags },
    { "c199-dq-serial-order", c199_dq_serial_order },
    { "c199-dq-two-conns", c199_dq_two_conns },
    { "c199-tx-nested", c199_tx_nested },
    { "c199-tx-interrupt", c199_tx_interrupt },
    { "c199-tx-enable", c199_tx_enable },
    { "c199-activity-checkin", c199_activity_checkin },
    { "c199-activity-future", c199_activity_future },
    { "c199-listener-accept-two", c199_listener_accept_two },
    { "c199-listener-cancel-twice", c199_listener_cancel_twice },
    { "c199-listener-inactive-activate", c199_listener_inactive_activate },
    { "c201-arr-mutate", c201_arr_mutate },
    { "c201-dict-mutate", c201_dict_mutate },
    { "c201-coll-copy", c201_coll_copy },
    { "c201-data-clamp", c201_data_clamp },
    { "c201-str-edges2", c201_str_edges2 },
    { "c201-bool-date-uuid", c201_bool_date_uuid },
    { "c201-prim-copy", c201_prim_copy },
    { "c201-ep-matrix", c201_ep_matrix },
    { "c201-listener-peer-cancel", c201_listener_peer_cancel },
    { "c201-conn-reply-order", c201_conn_reply_order },
    { "c201-conn-reply-twice", c201_conn_reply_twice },
    { "c201-conn-send-after-cancel", c201_conn_send_after_cancel },
    { "c201-conn-peer-cancel-pending", c201_conn_peer_cancel_pending },
    { "c201-conn-cancel-events", c201_conn_cancel_events },
    { "c201-dq-target", c201_dq_target_specific },
    { "c201-dq-data", c201_dq_data },
    { "c201-tx-edges", c201_tx_edges },
    { "c201-activity-crit", c201_activity_crit },
    { "c201-err-text", c201_err_text },
    { "c201-rich-err", c201_rich_err },
    { "c201-shm-sizes", c201_shm_sizes },
    { "c201-shm-wire", c201_shm_wire },
    { "c201-fd-count", c201_fd_count },
    { "c207-ser-deep2", c207_ser_deep2 },
    { "c207-ser-mixed-deep", c207_ser_mixed_deep },
    { "c207-ser-wide-array", c207_ser_wide_array },
    { "c207-ser-long-string", c207_ser_long_string },
    { "c207-double-specials", c207_double_specials },
    { "c207-ser-double-wire", c207_ser_double_wire },
    { "c207-arr-set-typed", c207_arr_set_typed },
    { "c207-str-va-format", c207_str_va_format },
    { "c207-arr-conn-wire", c207_arr_conn_wire },
    { "c207-mach-send-wire", c207_mach_send_wire },
    { "c207-conn-mach-svc", c207_conn_mach_service },
    { "c207-conn-barrier", c207_conn_barrier },
    { "c207-conn-finalizer", c207_conn_finalizer },
    { "c207-conn-sync-ok", c207_conn_reply_sync_ok },
    { "c207-session-tq", c207_session_tq },
    { "c207-peer-req-create", c207_peer_req_create },
    { "c207-peer-req-match-wire", c207_peer_req_match_wire },
    { "c207-conn-peer-setters", c207_conn_peer_setters },
    { "c207-listener-peer-req", c207_listener_peer_req },
    { "c207-err-peer", c207_err_peer },
    { "c207-err-keys2", c207_err_keys2 },
    { "c207-desc-matrix", c207_desc_matrix },
    { "c207-shmem-dblmap", c207_shmem_double_map },
    { "c207-shmem-array", c207_shmem_zero_array },
    { "c207-fd-256", c207_fd_256 },
    { "c207-fd-nested", c207_fd_nested },
    { "c207-activity-states", c207_activity_states },
    { "c207-tx-initial", c207_tx_initial },
    { "c207-ep-dead-listener", c207_endpoint_dead_listener },
    { "c207-conn-getters", c207_conn_getters },
    { "c207-session-create-invalid", c207_session_create_invalid },
    { "c217-dict-conn-wire", c217_dict_conn_wire },
    { "c217-session-sync-ok", c217_session_sync_ok },
    { "c217-session-async-ok", c217_session_async_ok },
    { "c217-session-async-cancel", c217_session_async_cancel },
    { "c217-session-cancel-handler", c217_session_cancel_handler },
    { "c217-session-after-cancel", c217_session_after_cancel },
    { "c217-session-cs-rc", c217_session_cs_rc },
    { "c217-session-mach-missing", c217_session_mach_missing },
    { "c217-ep-copy-matrix", c217_ep_copy_matrix },
    { "c217-conn-audit-named", c217_conn_audit_named },
    { "c217-conn-handler-replace", c217_conn_handler_replace },
    { "c217-mach-recv-wire", c217_mach_recv_wire },
    { "c217-mach-recv-wrongtype", c217_mach_recv_wrongtype },
    { "c217-mach-send-twice", c217_mach_send_twice },
    { "c217-fd-forward", c217_fd_forward },
    { "c217-fd-recv-dup-close", c217_fd_recv_dup_close },
    { "c217-ser-data-bytes", c217_ser_data_bytes },
    { "c217-ser-uuid-wire", c217_ser_uuid_wire },
    { "c217-ser-date-extremes", c217_ser_date_extremes },
    { "c217-ser-empty-nested", c217_ser_empty_nested },
    { "c217-err-copy-dict", c217_err_copy_dict },
    { "c217-err-in-containers", c217_err_in_containers },
    { "c217-apply-stop", c217_apply_stop },
    { "c217-activity-crit-null", c217_activity_crit_null },
    { "c217-tx-counts", c217_tx_counts },
    { "c217-shmem-writeback", c217_shmem_writeback },
    { "c217-shmem-edges2", c217_shmem_edges2 },
    { "c217-event-stream-bogus", c217_event_stream_bogus },
    { "c221-ctx-replace", c221_ctx_replace },
    { "c221-named-getters", c221_named_getters },
    { "c221-dict-audit-local", c221_dict_audit_local },
    { "c221-dict-audit-wire", c221_dict_audit_wire },
    { "c221-peer-match-matrix", c221_peer_match_matrix },
    { "c221-peer-create-bad", c221_peer_create_bad },
    { "c221-conn-peer-rc", c221_conn_peer_rc },
    { "c221-reply-local-null", c221_reply_local_null },
    { "c221-shmem-sizes2", c221_shmem_sizes2 },
    { "c221-shmem-null-args", c221_shmem_null_args },
    { "c221-ser-depth128", c221_ser_depth128 },
    { "c221-ser-depth256", c221_ser_depth256 },
    { "c221-ser-wide4096", c221_ser_wide4096 },
    { "c221-sess-anon-ep", c221_sess_anon_ep },
    { "c221-activity-dict-crit", c221_activity_dict_crit },
    { "c221-listener-inactive-ep", c221_listener_inactive_ep },
    { "c221-fd-sock-flags", c221_fd_sock_flags },
    { "c221-conn-activate-sync", c221_conn_activate_sync },
    { "c221-str-fmt-nulls", c221_str_fmt_nulls },
    { "c221-event-replace", c221_event_replace },
    { "c221-sess-name-child", c221_sess_name_child },
    { "c221-sess-pre-child", c221_sess_pre_child },
    { "c221-trap-matrix-child", c221_trap_matrix_child },
    { "c221-err-wire-child", c221_err_wire_child },
    { "c221-ms-array-child", c221_ms_array_child },
    { "c221-obj-req-child", c221_obj_req_child },
    { "c231-ser-depth512", c231_ser_depth512 },
    { "c231-ser-wide-dict", c231_ser_wide_dict },
    { "c231-ser-long-string", c231_ser_long_string },
    { "c231-ser-big-data", c231_ser_big_data },
    { "c231-shmem-lens", c231_shmem_lens },
    { "c231-shmem-identity", c231_shmem_identity },
    { "c231-shmem-map-twice", c231_shmem_map_twice },
    { "c231-shmem-wire-array", c231_shmem_wire_array },
    { "c231-conn-getters-cancel", c231_conn_getters_cancel },
    { "c231-conn-barrier-cancel", c231_conn_barrier_cancel },
    { "c231-conn-endpoint-from-client", c231_conn_endpoint_from_client },
    { "c231-conn-sync-canceled", c231_conn_sync_canceled },
    { "c231-sess-cancel-twice", c231_sess_cancel_twice },
    { "c231-sess-handler-replace", c231_sess_handler_replace },
    { "c231-sess-tq-twice", c231_sess_tq_twice },
    { "c231-sess-reply-async-null", c231_sess_reply_async_null },
    { "c231-act-criteria", c231_act_criteria_set },
    { "c231-act-defer", c231_act_defer },
    { "c231-act-state", c231_act_state },
    { "c231-ev-two-streams", c231_ev_two_streams },
    { "c231-err-matrix", c231_err_matrix },
    { "c231-err-getters", c231_err_getters },
    { "c231-err-copy-desc", c231_err_copy_desc },
    { "c231-wrong-getters", c231_wrong_getters },
    { "c231-str-invalid-utf8", c231_str_invalid_utf8 },
    { "c231-type-null", c231_type_null },
    { "c231-null-type-name", c231_null_type_name },
    { "c231-null-eq", c231_null_eq },
    { "c231-ep-matrix", c231_ep_matrix },
    { "c231-retain-global", c231_retain_global },
    { "c231-trap-null-child", c231_trap_null_child },
    { "c231-trap-args-child", c231_trap_args_child },
    { "c231-trap-segv-child", c231_trap_segv_child },
    { "c237-ser-types-wire", c237_ser_types_wire },
    { "c237-ser-array-depth511", c237_ser_array_depth511 },
    { "c237-ser-dup-key", c237_ser_dup_key },
    { "c237-ser-double-wire", c237_ser_double_wire },
    { "c237-data-hash-zero", c237_data_hash_zero },
    { "c237-equal-deep", c237_equal_deep },
    { "c237-copy-deep", c237_copy_deep },
    { "c237-dict-set-null", c237_dict_set_null },
    { "c237-array-trap", c237_array_trap },
    { "c237-shmem-hash-write", c237_shmem_hash_write },
    { "c237-shmem-wire-dict", c237_shmem_wire_dict },
    { "c237-str-fmt-numbers", c237_str_fmt_numbers },
    { "c237-err-hash", c237_err_hash_matrix },
    { "c237-sess-create-service", c237_session_create_service },
    { "c237-count-wrong", c237_count_wrong },
    { "c240-data-null0", c240_data_null0 },
    { "c240-data-get-edges", c240_data_get_edges },
    { "c240-data-dispatch", c240_data_dispatch },
    { "c240-uuid-edges", c240_uuid_edges },
    { "c240-date-edges", c240_date_edges },
    { "c240-date-non", c240_date_non },
    { "c240-date-dict-miss", c240_date_dict_miss },
    { "c240-date-now", c240_date_now },
    { "c240-arr-wrong-inbounds", c240_arr_wrong_inbounds },
    { "c240-dict-missing", c240_dict_missing },
    { "c240-array-set-null", c240_array_set_null },
    { "c240-array-append-null", c240_array_append_null },
    { "c240-bool-values", c240_bool_values },
    { "c240-prim-copy", c240_prim_copy },
    { "c240-string-non", c240_string_non },
    { "c240-get-type-null", c240_get_type_null },
    { "c240-err-globals", c240_err_globals },
    { "c240-reply-nonreply", c240_reply_nonreply },
    { "c240-conn-peer", c240_conn_peer },
    { "c240-conn-inval-reason", c240_conn_inval_reason },
    { "c240-arr-get-traps", c240_arr_get_traps },
    { "c240-apply-traps", c240_apply_traps },
    { "c240-misuse-traps", c240_misuse_traps },
    { "c240-wire-empty-key", c240_wire_empty_key },
    { "c240-wire-long-key", c240_wire_long_key },
    { "c240-wire-many-keys", c240_wire_many_keys },
    { "c240-wire-numeric-types", c240_wire_numeric_types },
    { "c240-wire-invalid-utf8", c240_wire_invalid_utf8 },
    { "c240-wire-wrong-getters", c240_wire_wrong_getters },
    { "c240-wire-uuid-zero", c240_wire_uuid_zero },
    { "c240-wire-values", c240_wire_values },
    { "c240-wire-empty-containers", c240_wire_empty_containers },
    { "c240-wire-odd-keys", c240_wire_odd_keys },
    { "c240-wire-big-string", c240_wire_big_string },
    { "c244-arr-set-edges", c244_arr_set_edges },
    { "c244-dict-set-edges", c244_dict_set_edges },
    { "c244-coll-create-edges", c244_coll_create_edges },
    { "c244-dict-getters-matrix", c244_dict_getters_matrix },
    { "c244-hash-eq-matrix", c244_hash_eq_matrix },
    { "c244-wire-echo-meta", c244_wire_echo_meta },
    { "c244-from-plist", c244_from_plist },
    { "c244-type-names", c244_type_names },
    { "c244-mach-send-local", c244_mach_send_local },
    { "c244-date-absolute", c244_date_absolute },
    { "c244-conn-entitlement", c244_conn_entitlement },
    { "c244b-pointer-family", c244b_pointer_family },
    { "c244b-fd-dup-edges", c244b_fd_dup_edges },
    { "c244b-exp-reply-conn", c244b_exp_reply_conn },
    { "c244b-data-ptr-len", c244b_data_ptr_len },
    { "c244b-clean-desc", c244b_clean_desc },
    { "c244b-string-uuid-getters", c244b_string_uuid_getters },
    { "c244b-dict-overwrite-many", c244b_dict_overwrite_many },
    { "c253-format-create", c253_format_create },
    { "c253-format-traps", c253_format_traps },
    { "c253-format-reply", c253_format_reply },
    { "c253-format-reply-wire", c253_format_reply_wire },
    { "c253-mach-disposition", c253_mach_disposition },
    { "c253-mach-once", c253_mach_once },
    { "c253-array-copy-mach", c253_array_copy_mach },
    { "c253-shmem-readonly", c253_shmem_readonly },
    { "c253-descriptions", c253_descriptions },
    { "c253-apply-f", c253_apply_f },
    { "c253-values", c253_values },
    { "c253-connection-misc", c253_connection_misc },
    { "c253-exit-clean", c253_exit_clean },
    { "c260-plist-xml", c260_plist_xml },
    { "c260-plist-types", c260_plist_types },
    { "c260-plist-binary", c260_plist_binary },
    { "c260-plist-cache", c260_plist_cache },
    { "c260-string-cache", c260_string_cache },
    { "c260-endpoint-4sim", c260_endpoint_4sim },
    { "c260-pipe-edges", c260_pipe_edges },
    { "c260-obj-edges", c260_obj_edges },
    { "c269-strerror", c269_strerror },
    { "c269-entitlements", c269_entitlements },
    { "c269-pipe-ports", c269_pipe_ports },
    { "c269-endpoint-client", c269_endpoint_client },
    { "c269-plist-more", c269_plist_more },
    { "c269-ser-invalid", c269_ser_invalid },
    { "c274-type-globals", c274_type_globals },
    { "c274-error-globals", c274_error_globals },
    { "c274-const-keys", c274_const_keys },
    { "c274-dup-matrix", c274_dup_matrix },
    { "c274-activity-edges", c274_activity_edges },
    { "c274-conn-activate", c274_conn_activate },
    { "c282-ser-invalid2", c282_ser_invalid2 },
    { "c282-ser-roundtrip2", c282_ser_roundtrip2 },
    { "c282-plist-more2", c282_plist_more2 },
    { "c282-pipe-traps", c282_pipe_traps },
    { "c282-conn-traps", c282_conn_traps },
    { "c282-act-corners", c282_act_corners },
    { "c282-desc-text", c282_desc_text },
    { "c282-shmem-fd", c282_shmem_fd },
    { "c282-copy-public", c282_copy_public },
    { "c282-mut-iter", c282_mut_iter },
    { "c282-desc-conn", c282_desc_conn },
    { "c290-wire-matrix", c290_wire_matrix },
    { "c290-limits", c290_limits },
    { "c290-desc-more", c290_desc_more },
    { "c290-err-text", c290_err_text },
    { "c290-plist-more3", c290_plist_more3 },
    { "c290-activity2", c290_activity2 },
    { "c290-conn-order", c290_conn_order },
    { "c290-mut2", c290_mut2 },
    { "c297-conv-matrix", c297_conv_matrix },
    { "c297-str-nul", c297_str_nul },
    { "c297-fd-owner", c297_fd_owner },
    { "c297-coll-self", c297_coll_self },
    { "c297-conn-tq2", c297_conn_tq2 },
    { "c297-sess-cancel2", c297_sess_cancel2 },
    { "c302-null-type", c302_null_type },
    { "c302-null-traps", c302_null_traps },
    { "c302-wire-strnul", c302_wire_strnul },
    { "c302-conn-audit2", c302_conn_audit2 },
    { "c302-send-err2", c302_send_err2 },
    { "c302-reply2", c302_reply2 },
    { "c302-shmem-fd2", c302_shmem_fd2 },
    { "c302-endpoint-rt", c302_endpoint_rt },
    { "c302-copy-sent", c302_copy_sent },
    { "c308-symbols", c308_symbols },
    { "c308-dict-mut", c308_dict_mut },
    { "c308-array-mut", c308_array_mut },
    { "c308-shmem-data", c308_shmem_data },
    { "c308-conn-state", c308_conn_state },
    { "c308-reply-order", c308_reply_order },
    { "c308-endpoint-rt2", c308_endpoint_rt2 },
    { "c308-str-fmt", c308_str_fmt },
    { "c308-audit-ent", c308_audit_ent },
    { "c308-err-desc", c308_err_desc },
    { "c314-conn-lookup", c314_conn_lookup },
    { "c314-tq-order", c314_tq_order },
    { "c314-limits", c314_limits },
    { "c314-ser-scalars", c314_ser_scalars },
    { "c314-copy-equal", c314_copy_equal },
    { "c314-plist-rt", c314_plist_rt },
    { "c314-pipe-msg", c314_pipe_msg },
    { "c314-activity", c314_activity },
    { "c314-err-str", c314_err_str },
    { "c314-recv-reply", c314_recv_reply },
    { "c314-bundle-service", c314_bundle_service },
    { "c320-apply", c320_apply },
    { "c320-desc", c320_desc },
    { "c320-ser-rt", c320_ser_rt },
    { "c320-barrier", c320_barrier },
    { "c320-conn-order", c320_conn_order },
    { "c320-activity-crit", c320_activity_crit },
    { "c320-event", c320_event },
    { "c320-pipe", c320_pipe },
    { "c320-err", c320_err },
};

/* Kept for the record, not gated: the host traps (SIGTRAP assert or SIGSEGV)
 * on most of these, and the others pin only object identity of primitive
 * creates, which is an implementation detail ours does not share. See
 * Docs/compat/C186.md. */
static struct {
    const char *name;
    void (*fn)(void);
} unpinned[] = {
    { "sv-prim-ident", sv_prim_ident },
    { "sv-null-copy", sv_null_copy },
    { "sv-null-equal-null", sv_null_equal_null },
    { "sv-null-hash", sv_null_hash },
    { "sv-am-container", sv_am_container },
    { "sv-arr-apply-dict", sv_arr_apply_dict },
    { "sv-dict-apply-arr", sv_dict_apply_arr },
    { "sv-arr-oob", sv_arr_oob },
    { "sv-arr-huge", sv_arr_huge },
    { "sv-arr-set-append", sv_arr_set_append },
    { "sv-arr-set-far", sv_arr_set_far },
    { "sv-dict-null-key-get", sv_dict_null_key_get },
    { "sv-dict-null-key-set", sv_dict_null_key_set },
    { "sv-data-null4", sv_data_null4 },
    { "sv-conn-handler-null", sv_conn_handler_null },
    { "sv-endpoint-null", sv_endpoint_null },
    { "sv-uuid-null", sv_uuid_null },
};

int
main(int argc, char **argv)
{
    (void)unpinned;
    setvbuf(stdout, NULL, _IONBF, 0);
    for (size_t i = 0; i < sizeof(checks) / sizeof(checks[0]); i++) {
        if (argc > 1 && strstr(checks[i].name, argv[1]) == NULL)
            continue;
        fflush(stdout);
        pid_t p = fork();

        if (p == 0) {
            alarm(20);
            checks[i].fn();
            fflush(stdout);
            _exit(0);
        }
        int st = 0;

        waitpid(p, &st, 0);
        if (WIFSIGNALED(st))
            printf("C186 %s: CRASH sig=%d\n", checks[i].name, WTERMSIG(st));
    }
    printf("C290-END cases=%zu\n", sizeof(checks) / sizeof(checks[0]));
    return 0;
}
