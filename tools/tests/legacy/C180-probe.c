// SPDX-License-Identifier: MPL-2.0
// C180 probe: libxpc wire serializer round-trip of every value type, shmem
// and mach send rights over an in-process connection, and event-handler
// edges. Each case runs in a forked child with an alarm, so a hang or crash
// is one line instead of losing the run. Values only - no addresses, ports,
// pids or fds. Host golden: C180-probe.host.txt.
#include <xpc/xpc.h>
#include <dispatch/dispatch.h>
#include <mach/mach.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

/* SPI implemented by both Apple libxpc and Eden libxpc. */
extern size_t xpc_shmem_get_length(xpc_object_t);
extern const char *xpc_type_get_name(xpc_type_t);
extern xpc_object_t xpc_mach_send_create(mach_port_t);
extern mach_port_t xpc_mach_send_copy_right(xpc_object_t);
extern mach_port_t xpc_mach_send_get_right(xpc_object_t);

static dispatch_queue_t
mkq(void)
{
    return dispatch_queue_create("c180.probe", NULL);
}

static int
wait_ms(dispatch_semaphore_t sem, long ms)
{
    dispatch_time_t t = dispatch_time(DISPATCH_TIME_NOW, ms * 1000000LL);
    return dispatch_semaphore_wait(sem, t) == 0 ? 0 : 1;
}

static void
dump_double(const char *k, double v)
{
    uint64_t b;
    memcpy(&b, &v, sizeof(b));
    printf("%s=double:%.17g:%016llx ", k, v, (unsigned long long)b);
}

static void
dump_key(xpc_object_t d, const char *k)
{
    xpc_object_t o = xpc_dictionary_get_value(d, k);
    xpc_type_t t = xpc_get_type(o);
    const char *tn = xpc_type_get_name(t);

    if (t == XPC_TYPE_NULL) {
        printf("%s=null ", k);
    } else if (t == XPC_TYPE_BOOL) {
        printf("%s=bool:%d ", k, xpc_bool_get_value(o));
    } else if (t == XPC_TYPE_INT64) {
        printf("%s=int64:%lld ", k, (long long)xpc_int64_get_value(o));
    } else if (t == XPC_TYPE_UINT64) {
        printf("%s=uint64:%llu ", k,
            (unsigned long long)xpc_uint64_get_value(o));
    } else if (t == XPC_TYPE_DOUBLE) {
        dump_double(k, xpc_double_get_value(o));
    } else if (t == XPC_TYPE_STRING) {
        printf("%s=string:[%s] ", k, xpc_string_get_string_ptr(o));
    } else if (t == XPC_TYPE_DATA) {
        const uint8_t *p = xpc_data_get_bytes_ptr(o);
        size_t n = xpc_data_get_length(o);
        printf("%s=data:%zu:", k, n);
        for (size_t i = 0; i < n && i < 8; i++)
            printf("%02x", p[i]);
        printf(" ");
    } else if (t == XPC_TYPE_DATE) {
        printf("%s=date:%lld ", k, (long long)xpc_date_get_value(o));
    } else if (t == XPC_TYPE_UUID) {
        const uint8_t *p = xpc_uuid_get_bytes(o);
        printf("%s=uuid:", k);
        for (int i = 0; i < 16; i++)
            printf("%02x", p[i]);
        printf(" ");
    } else if (t == XPC_TYPE_ARRAY) {
        printf("%s=array:%zu ", k, xpc_array_get_count(o));
    } else if (t == XPC_TYPE_DICTIONARY) {
        printf("%s=dict ", k);
    } else {
        printf("%s=%s ", k, tn ? tn : "?");
    }
}

static void
case_ser_types(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block xpc_object_t back = NULL;
    xpc_connection_t l, c;
    xpc_object_t msg;
    uint8_t blob[6] = { 0x00, 0x01, 0xfe, 0xff, 'x', 0x00 };
    uint8_t uu[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };

    l = xpc_connection_create(NULL, q);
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
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY) {
            back = ev;
            xpc_retain(back);
            dispatch_semaphore_signal(sem);
        }
    });
    xpc_connection_resume(c);

    msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_value(msg, "null", xpc_null_create());
    xpc_dictionary_set_bool(msg, "true", true);
    xpc_dictionary_set_bool(msg, "false", false);
    xpc_dictionary_set_int64(msg, "i64min", INT64_MIN);
    xpc_dictionary_set_int64(msg, "i64max", INT64_MAX);
    xpc_dictionary_set_int64(msg, "i64neg", -1);
    xpc_dictionary_set_uint64(msg, "u64max", UINT64_MAX);
    xpc_dictionary_set_uint64(msg, "u64zero", 0);
    xpc_dictionary_set_double(msg, "dbl", -2.25);
    xpc_dictionary_set_string(msg, "str", "hello");
    xpc_dictionary_set_string(msg, "strempty", "");
    xpc_dictionary_set_data(msg, "data", blob, sizeof(blob));
    xpc_dictionary_set_date(msg, "date", 1234567890);
    xpc_dictionary_set_uuid(msg, "uuid", uu);
    xpc_object_t arr = xpc_array_create(NULL, 0);
    xpc_array_append_value(arr, xpc_int64_create(42));
    xpc_array_append_value(arr, xpc_string_create("in-array"));
    xpc_dictionary_set_value(msg, "arr", arr);
    xpc_object_t sub = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_uint64(sub, "k", 7);
    xpc_dictionary_set_value(msg, "sub", sub);
    xpc_release(sub);
    xpc_release(arr);

    xpc_connection_send_message(c, msg);
    int rc = wait_ms(sem, 5000);
    printf("C180 ser: rc=%d equal=%d\n", rc,
        back != NULL && xpc_equal(msg, back));
    const char *keys[] = { "null", "true", "false", "i64min", "i64max",
        "i64neg", "u64max", "u64zero", "dbl", "str", "strempty", "data",
        "date", "uuid", "arr", "sub" };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
        dump_key(back, keys[i]);
    printf("\n");
    xpc_object_t a = xpc_dictionary_get_value(back, "arr");
    printf("C180 ser arr: a0=%lld a1=[%s]\n",
        (long long)xpc_array_get_int64(a, 0),
        xpc_array_get_string(a, 1) ? xpc_array_get_string(a, 1) : "-");
    printf("C180 ser sub: k=%llu missing_null=%d\n",
        (unsigned long long)xpc_dictionary_get_uint64(
            xpc_dictionary_get_value(back, "sub"), "k"),
        xpc_dictionary_get_value(back, "missing") == NULL);
    xpc_release(back);
    xpc_release(msg);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
case_ser_nums(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block xpc_object_t back = NULL;
    xpc_connection_t l, c;
    xpc_object_t msg;
    const double dvals[] = { 0.0, -0.0, 0.5, -2.25, 1e300, 5e-324 };
    const char *dkeys[] = { "d0", "dneg0", "dhalf", "dneg", "dbig", "dtiny" };

    l = xpc_connection_create(NULL, q);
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
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY) {
            back = ev;
            xpc_retain(back);
            dispatch_semaphore_signal(sem);
        }
    });
    xpc_connection_resume(c);

    msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_int64(msg, "imin", INT64_MIN);
    xpc_dictionary_set_int64(msg, "imax", INT64_MAX);
    xpc_dictionary_set_uint64(msg, "umax", UINT64_MAX);
    xpc_dictionary_set_uint64(msg, "uhalf", UINT64_C(0x8000000000000000));
    for (int i = 0; i < 6; i++)
        xpc_dictionary_set_double(msg, dkeys[i], dvals[i]);
    xpc_dictionary_set_date(msg, "dnegdate", -1);

    xpc_connection_send_message(c, msg);
    int rc = wait_ms(sem, 5000);
    printf("C180 nums: rc=%d equal=%d\n", rc,
        back != NULL && xpc_equal(msg, back));
    const char *keys[] = { "imin", "imax", "umax", "uhalf", "d0", "dneg0",
        "dhalf", "dneg", "dbig", "dtiny", "dnegdate" };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
        dump_key(back, keys[i]);
    printf("\n");
    printf("C180 nums types: imin=%s umax=%s\n",
        xpc_type_get_name(xpc_get_type(xpc_dictionary_get_value(back, "imin"))),
        xpc_type_get_name(xpc_get_type(xpc_dictionary_get_value(back, "umax"))));
    xpc_release(back);
    xpc_release(msg);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
case_shmem_wire(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    size_t ps = (size_t)getpagesize();
    char *reg = mmap(NULL, ps, PROT_READ | PROT_WRITE,
        MAP_SHARED | MAP_ANON, -1, 0);
    char *reg2 = mmap(NULL, ps, PROT_READ | PROT_WRITE,
        MAP_SHARED | MAP_ANON, -1, 0);
    __block uint64_t len_ge = 0, len_mod = 0, map_ok = 0, first = 0, last = 0;
    __block uint64_t back_map = 0, back_first = 0;
    __block int rc = 1;
    xpc_connection_t l, c;
    xpc_object_t msg;

    if (reg == MAP_FAILED || reg2 == MAP_FAILED)
        return;
    memset(reg, 'A', ps);
    memset(reg2, 'B', ps);

    l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            xpc_object_t sh = xpc_dictionary_get_value(m, "s");
            size_t len = xpc_shmem_get_length(sh);
            void *map = NULL;
            size_t ml = xpc_shmem_map(sh, &map);
            xpc_object_t r = xpc_dictionary_create_reply(m);
            if (r == NULL)
                return;
            xpc_dictionary_set_uint64(r, "len_ge", len >= 16);
            xpc_dictionary_set_uint64(r, "len_mod", len % ps);
            xpc_dictionary_set_uint64(r, "map_ok", map != NULL && ml >= 16);
            xpc_dictionary_set_uint64(r, "first",
                map != NULL ? (unsigned char)((char *)map)[0] : '?');
            xpc_dictionary_set_uint64(r, "last",
                map != NULL ? (unsigned char)((char *)map)[15] : '?');
            xpc_dictionary_set_uint64(r, "type_is_shmem",
                xpc_get_type(sh) == XPC_TYPE_SHMEM);
            xpc_dictionary_set_value(r, "back", xpc_shmem_create(reg2, 16));
            xpc_connection_send_message(
                xpc_dictionary_get_remote_connection(m), r);
            xpc_release(r);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);

    msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_value(msg, "s", xpc_shmem_create(reg, 16));
    xpc_connection_send_message_with_reply(c, msg, q, ^(xpc_object_t r) {
        if (xpc_get_type(r) == XPC_TYPE_DICTIONARY) {
            rc = 0;
            len_ge = xpc_dictionary_get_uint64(r, "len_ge");
            len_mod = xpc_dictionary_get_uint64(r, "len_mod");
            map_ok = xpc_dictionary_get_uint64(r, "map_ok");
            first = xpc_dictionary_get_uint64(r, "first");
            last = xpc_dictionary_get_uint64(r, "last");
            xpc_object_t b = xpc_dictionary_get_value(r, "back");
            void *map = NULL;
            size_t ml = xpc_shmem_map(b, &map);
            back_map = map != NULL && ml >= 16;
            back_first = map != NULL ? (unsigned char)((char *)map)[0] : '?';
        }
        dispatch_semaphore_signal(sem);
    });
    wait_ms(sem, 5000);
    printf("C180 shmem: rc=%d tx=%s has_port=%d len_ge=%llu len_mod_ps=%llu "
        "map=%llu first=%c last=%c back_map=%llu back_first=%c\n", rc,
        xpc_type_get_name(xpc_get_type(xpc_dictionary_get_value(msg, "s"))),
        xpc_shmem_get_length(xpc_dictionary_get_value(msg, "s")) > 0,
        (unsigned long long)len_ge, (unsigned long long)len_mod,
        (unsigned long long)map_ok, (int)first, (int)last,
        (unsigned long long)back_map, (int)back_first);
    xpc_release(msg);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
case_machsend_wire(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    mach_port_t rp = MACH_PORT_NULL;
    __block uint64_t type_ok = 0, get_nonnull = 0, get_eq = 0;
    __block uint64_t copy_nonnull = 0, copy_eq = 0;
    xpc_connection_t l, c;
    xpc_object_t msg, ms;

    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
        &rp) != KERN_SUCCESS)
        return;
    mach_port_insert_right(mach_task_self(), rp, rp, MACH_MSG_TYPE_MAKE_SEND);
    ms = xpc_mach_send_create(rp);

    l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            xpc_object_t o = xpc_dictionary_get_value(m, "m");
            mach_port_t g = xpc_mach_send_get_right(o);
            mach_port_t cp = xpc_mach_send_copy_right(o);
            xpc_object_t r = xpc_dictionary_create_reply(m);
            if (r == NULL)
                return;
            xpc_dictionary_set_uint64(r, "type_ok",
                xpc_type_get_name(xpc_get_type(o)) != NULL &&
                strcmp(xpc_type_get_name(xpc_get_type(o)),
                "mach send right") == 0);
            xpc_dictionary_set_uint64(r, "get_nonnull", g != MACH_PORT_NULL);
            xpc_dictionary_set_uint64(r, "get_eq", g == rp);
            xpc_dictionary_set_uint64(r, "copy_nonnull", cp != MACH_PORT_NULL);
            xpc_dictionary_set_uint64(r, "copy_eq", cp == rp);
            if (cp != MACH_PORT_NULL)
                mach_port_deallocate(mach_task_self(), cp);
            xpc_connection_send_message(
                xpc_dictionary_get_remote_connection(m), r);
            xpc_release(r);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);

    msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_value(msg, "m", ms);
    xpc_connection_send_message_with_reply(c, msg, q, ^(xpc_object_t r) {
        if (xpc_get_type(r) == XPC_TYPE_DICTIONARY) {
            type_ok = xpc_dictionary_get_uint64(r, "type_ok");
            get_nonnull = xpc_dictionary_get_uint64(r, "get_nonnull");
            get_eq = xpc_dictionary_get_uint64(r, "get_eq");
            copy_nonnull = xpc_dictionary_get_uint64(r, "copy_nonnull");
            copy_eq = xpc_dictionary_get_uint64(r, "copy_eq");
        }
        dispatch_semaphore_signal(sem);
    });
    wait_ms(sem, 5000);
    printf("C180 machsend: tx=%s type_ok=%llu get_nonnull=%llu get_eq=%llu "
        "copy_nonnull=%llu copy_eq=%llu\n",
        xpc_type_get_name(xpc_get_type(ms)), (unsigned long long)type_ok,
        (unsigned long long)get_nonnull, (unsigned long long)get_eq,
        (unsigned long long)copy_nonnull, (unsigned long long)copy_eq);
    xpc_release(msg);
    xpc_release(ms);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
    mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, -1);
    mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_RECEIVE, -1);
}

static void
case_handler_edges(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    dispatch_semaphore_t rsem = dispatch_semaphore_create(0);
    __block int h1 = 0, h2 = 0, cli_dict_events = 0, reply_ok = 0;
    __block xpc_connection_t peer = NULL;
    xpc_connection_t l, c;
    xpc_object_t msg;

    l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        peer = p;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) == XPC_TYPE_DICTIONARY)
                h1++;
            dispatch_semaphore_signal(sem);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY)
            cli_dict_events++;
    });
    xpc_connection_resume(c);

    msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_uint64(msg, "n", 1);
    xpc_connection_send_message(c, msg);
    int w1 = wait_ms(sem, 5000);

    xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
        if (xpc_get_type(m) == XPC_TYPE_DICTIONARY) {
            h2++;
            xpc_object_t r = xpc_dictionary_create_reply(m);
            if (r != NULL) {
                xpc_connection_send_message(
                    xpc_dictionary_get_remote_connection(m), r);
                xpc_release(r);
            }
        }
        dispatch_semaphore_signal(sem);
    });
    xpc_dictionary_set_uint64(msg, "n", 2);
    xpc_connection_send_message(c, msg);
    int w2 = wait_ms(sem, 5000);

    xpc_connection_send_message_with_reply(c, msg, q, ^(xpc_object_t r) {
        if (xpc_get_type(r) == XPC_TYPE_DICTIONARY)
            reply_ok = 1;
        dispatch_semaphore_signal(rsem);
    });
    int w3 = wait_ms(rsem, 5000);

    printf("C180 handler: w=%d,%d,%d h1=%d h2=%d cli_dict=%d reply=%d\n",
        w1, w2, w3, h1, h2, cli_dict_events, reply_ok);
    xpc_release(msg);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static struct {
    const char *name;
    void (*fn)(void);
} checks[] = {
    { "ser-types", case_ser_types },
    { "ser-nums", case_ser_nums },
    { "shmem-wire", case_shmem_wire },
    { "machsend-wire", case_machsend_wire },
    { "handler-edges", case_handler_edges },
};

int
main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    for (size_t i = 0; i < sizeof(checks) / sizeof(checks[0]); i++) {
        fflush(stdout);
        pid_t p = fork();

        if (p == 0) {
            alarm(15);
            checks[i].fn();
            fflush(stdout);
            _exit(0);
        }
        int st = 0;

        waitpid(p, &st, 0);
        if (WIFSIGNALED(st))
            printf("C180 %s: CRASH sig=%d\n", checks[i].name,
                WTERMSIG(st));
    }
    printf("C180-END cases=%zu\n", sizeof(checks) / sizeof(checks[0]));
    return 0;
}
