// SPDX-License-Identifier: MPL-2.0
// C174 probe: classic libxpc connection/endpoint behaviour with an
// in-process peer (anonymous listener + endpoint), pinning properties,
// messaging round-trips, suspend/resume queueing, cancel error semantics
// and activation. Each case runs in a forked child with an alarm, so a
// hang or crash is one line instead of losing the run. Values and short
// strings only - no addresses, pids, ports or fds.
// Host golden: C174-probe.host.txt.
#include <xpc/xpc.h>
#include <dispatch/dispatch.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/* SPI implemented by both Apple libxpc and Eden libxpc. */
extern int xpc_endpoint_compare(xpc_endpoint_t a, xpc_endpoint_t b);
extern xpc_connection_t xpc_dictionary_get_connection(xpc_object_t dict,
    const char *key);

static int
wait_ms(dispatch_semaphore_t sem, long ms)
{
    dispatch_time_t t = dispatch_time(DISPATCH_TIME_NOW, ms * 1000000LL);
    return dispatch_semaphore_wait(sem, t) == 0 ? 0 : 1;
}

static dispatch_queue_t
mkq(void)
{
    return dispatch_queue_create("c174.probe", NULL);
}

static void
case_props(void)
{
    dispatch_queue_t q = mkq();
    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_t l2 = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_set_event_handler(l2, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(l);
    xpc_connection_resume(l2);
    xpc_endpoint_t a = xpc_endpoint_create(l);
    xpc_endpoint_t b = xpc_endpoint_create(l);
    xpc_endpoint_t e2 = xpc_endpoint_create(l2);
    xpc_connection_t c = xpc_connection_create_from_endpoint(a);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);

    xpc_connection_set_context(l, (void *)0x1234);
    printf("C174 props: conn=%s ep=%s pid_self=%d euid_self=%d egid_self=%d "
        "name_null=%d ctx=%d ctx_client_null=%d\n",
        xpc_type_get_name(xpc_get_type(l)),
        xpc_type_get_name(xpc_get_type(a)),
        xpc_connection_get_pid(l) == getpid(),
        xpc_connection_get_euid(l) == geteuid(),
        xpc_connection_get_egid(l) == getegid(),
        xpc_connection_get_name(l) == NULL,
        xpc_connection_get_context(l) == (void *)0x1234,
        xpc_connection_get_context(c) == NULL);
    printf("C174 ep: same=%d twin=%d other=%d copy_same=%d equal=%d "
        "hash_eq=%d\n",
        xpc_endpoint_compare(a, a) == 0,
        xpc_endpoint_compare(a, b) == 0,
        xpc_endpoint_compare(a, e2) != 0,
        xpc_copy(a) == a, xpc_equal(a, b), xpc_hash(a) == xpc_hash(b));
    printf("C174 inval: fresh_null=%d\n",
        xpc_connection_copy_invalidation_reason(l) == NULL);
    xpc_release(c);
    xpc_release(e2);
    xpc_release(b);
    xpc_release(a);
    xpc_release(l2);
    xpc_release(l);
}

static void
case_roundtrip(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    xpc_connection_t l = xpc_connection_create(NULL, q);
    __block uint64_t got = 0;
    __block int peer_pid_self = 0, peer_euid_self = 0, peer_egid_self = 0;
    __block int peer_name_null = 0, asid_same = 0, remote_same = 0;

    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        peer_pid_self = xpc_connection_get_pid(p) == getpid();
        peer_euid_self = xpc_connection_get_euid(p) == geteuid();
        peer_egid_self = xpc_connection_get_egid(p) == getegid();
        peer_name_null = xpc_connection_get_name(p) == NULL;
        asid_same = xpc_connection_get_asid(p) ==
            xpc_connection_get_asid(l);
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            remote_same = xpc_dictionary_get_remote_connection(m) == p;
            xpc_object_t r = xpc_dictionary_create_reply(m);
            if (r == NULL)
                return;
            xpc_dictionary_set_uint64(r, "n",
                xpc_dictionary_get_uint64(m, "n") + 1);
            xpc_connection_send_message(
                xpc_dictionary_get_remote_connection(m), r);
            xpc_release(r);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_uint64(msg, "n", 41);
    xpc_connection_send_message_with_reply(c, msg, q, ^(xpc_object_t r) {
        if (xpc_get_type(r) == XPC_TYPE_DICTIONARY)
            got = xpc_dictionary_get_uint64(r, "n");
        dispatch_semaphore_signal(sem);
    });
    int rc = wait_ms(sem, 5000);
    printf("C174 rt: rc=%d got=%llu pid_self=%d euid_self=%d egid_self=%d "
        "name_null=%d asid_same=%d remote_same=%d\n", rc,
        (unsigned long long)got, peer_pid_self, peer_euid_self,
        peer_egid_self, peer_name_null, asid_same, remote_same);
    xpc_release(msg);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
case_sync(void)
{
    dispatch_queue_t q = mkq();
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
            xpc_dictionary_set_uint64(r, "n", 7);
            xpc_connection_send_message(
                xpc_dictionary_get_remote_connection(m), r);
            xpc_release(r);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_uint64(msg, "n", 1);
    xpc_object_t r = xpc_connection_send_message_with_reply_sync(c, msg);
    printf("C174 sync: type=%s n=%llu\n",
        xpc_get_type(r) == XPC_TYPE_DICTIONARY ? "dictionary" : "other",
        (unsigned long long)xpc_dictionary_get_uint64(r, "n"));
    xpc_release(r);
    xpc_release(msg);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
case_suspend(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    xpc_connection_t l = xpc_connection_create(NULL, q);
    __block int count = 0;
    __block xpc_connection_t peer = NULL;

    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        peer = p;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) == XPC_TYPE_DICTIONARY) {
                count++;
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
    xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_uint64(msg, "n", 1);
    xpc_connection_send_message(c, msg);
    int first = wait_ms(sem, 5000);
    xpc_connection_suspend(peer);
    xpc_connection_send_message(c, msg);
    int early = wait_ms(sem, 500);
    xpc_connection_resume(peer);
    int late = wait_ms(sem, 5000);
    printf("C174 susp: first=%d early=%d late=%d count=%d\n", first, early,
        late, count);
    xpc_release(msg);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
case_cancel(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    xpc_connection_t l = xpc_connection_create(NULL, q);

    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
                return;
            xpc_object_t r = xpc_dictionary_create_reply(m);
            if (r != NULL) {
                xpc_connection_send_message(
                    xpc_dictionary_get_remote_connection(m), r);
                xpc_release(r);
            }
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    static char desc[64] = "none";
    __block int errs = 0;
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) == XPC_TYPE_ERROR) {
            errs++;
            const char *s = xpc_dictionary_get_string(ev,
                XPC_ERROR_KEY_DESCRIPTION);
            snprintf(desc, sizeof desc, "%s", s != NULL ? s : "(null)");
            dispatch_semaphore_signal(sem);
        }
    });
    xpc_connection_resume(c);

    /* Establish first: the peer connection only exists after a message. */
    xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_connection_send_message_with_reply(c, msg, q,
        ^(xpc_object_t r) { (void)r; dispatch_semaphore_signal(sem); });
    int rc0 = wait_ms(sem, 5000);
    xpc_connection_cancel(l);
    int rc1 = wait_ms(sem, 5000);
    printf("C174 cancel: rc0=%d rc1=%d errs=%d desc=%s\n", rc0, rc1, errs,
        desc);
    xpc_connection_cancel(c);
    int rc2 = wait_ms(sem, 5000);
    const char *inval = xpc_connection_copy_invalidation_reason(c);
    printf("C174 cancel2: rc2=%d errs=%d desc=%s inval=%s\n", rc2, errs,
        desc, inval != NULL ? inval : "(null)");
    xpc_connection_send_message(c, msg);
    printf("C174 cancel3: send_ok=1 errs=%d\n", errs);
    xpc_release(msg);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
case_two_clients(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    xpc_connection_t l = xpc_connection_create(NULL, q);
    __block int conns = 0, msgs = 0, peers_distinct = 0;
    __block xpc_connection_t first = NULL;

    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        conns++;
        xpc_connection_t p = (xpc_connection_t)ev;
        if (first == NULL)
            first = p;
        else
            peers_distinct = first != p;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) == XPC_TYPE_DICTIONARY) {
                msgs++;
                dispatch_semaphore_signal(sem);
            }
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c1 = xpc_connection_create_from_endpoint(ep);
    xpc_connection_t c2 = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c1, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_set_event_handler(c2, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c1);
    xpc_connection_resume(c2);
    xpc_object_t m1 = xpc_dictionary_create(NULL, NULL, 0);
    xpc_object_t m2 = xpc_dictionary_create(NULL, NULL, 0);
    xpc_connection_send_message(c1, m1);
    xpc_connection_send_message(c2, m2);
    int r1 = wait_ms(sem, 5000);
    int r2 = wait_ms(sem, 5000);
    printf("C174 two: r1=%d r2=%d conns=%d msgs=%d peers_distinct=%d "
        "conn_equal=%d\n", r1, r2, conns, msgs, peers_distinct,
        xpc_equal(c1, c2));
    xpc_release(m1);
    xpc_release(m2);
    xpc_release(c1);
    xpc_release(c2);
    xpc_release(ep);
    xpc_release(l);
}

static void
case_dictconn(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    xpc_connection_t l = xpc_connection_create(NULL, q);
    __block int reply_nonnull = 0, remote_is_peer = 0, getconn_is_peer = 0;
    __block int reply_remote_is_peer = 0;

    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION) {
            dispatch_semaphore_signal(sem);
            return;
        }
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) != XPC_TYPE_DICTIONARY) {
                dispatch_semaphore_signal(sem);
                return;
            }
            xpc_object_t r = xpc_dictionary_create_reply(m);
            reply_nonnull = r != NULL;
            remote_is_peer = xpc_dictionary_get_remote_connection(m) == p;
            getconn_is_peer = xpc_dictionary_get_connection(m, "conn") == p;
            if (r != NULL)
                reply_remote_is_peer =
                    xpc_dictionary_get_remote_connection(r) == p;
            dispatch_semaphore_signal(sem);
            xpc_release(r);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(c);
    xpc_object_t plain = xpc_dictionary_create(NULL, NULL, 0);
    printf("C174 dictconn pre: reply_null=%d remote_null=%d\n",
        xpc_dictionary_create_reply(plain) == NULL,
        xpc_dictionary_get_remote_connection(plain) == NULL);
    xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_connection(msg, "conn", c);
    xpc_connection_send_message_with_reply(c, msg, q, ^(xpc_object_t r) {
        (void)r;
    });
    int rc = wait_ms(sem, 5000);
    printf("C174 dictconn: rc=%d reply=%d remote_peer=%d getconn_peer=%d "
        "reply_remote_peer=%d\n", rc, reply_nonnull, remote_is_peer,
        getconn_is_peer, reply_remote_is_peer);
    xpc_release(msg);
    xpc_release(plain);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static void
case_activate(void)
{
    dispatch_queue_t q = mkq();
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    xpc_connection_t l = xpc_connection_create(NULL, q);
    xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t p = (xpc_connection_t)ev;
        xpc_connection_set_event_handler(p, ^(xpc_object_t m) {
            if (xpc_get_type(m) == XPC_TYPE_DICTIONARY) {
                xpc_object_t r = xpc_dictionary_create_reply(m);
                xpc_dictionary_set_uint64(r, "n", 5);
                xpc_connection_send_message(
                    xpc_dictionary_get_remote_connection(m), r);
                xpc_release(r);
            }
        });
        xpc_connection_activate(p);
    });
    xpc_connection_activate(l);
    xpc_connection_activate(l);
    xpc_endpoint_t ep = xpc_endpoint_create(l);
    xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
    xpc_connection_set_event_handler(c, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_activate(c);
    xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
    __block uint64_t got = 0;
    xpc_connection_send_message_with_reply(c, msg, q, ^(xpc_object_t r) {
        if (xpc_get_type(r) == XPC_TYPE_DICTIONARY)
            got = xpc_dictionary_get_uint64(r, "n");
        dispatch_semaphore_signal(sem);
    });
    int rc = wait_ms(sem, 5000);
    printf("C174 act: rc=%d got=%llu\n", rc, (unsigned long long)got);
    xpc_release(msg);
    xpc_release(c);
    xpc_release(ep);
    xpc_release(l);
}

static struct {
    const char *name;
    void (*fn)(void);
} checks[] = {
    {"props", case_props},
    {"roundtrip", case_roundtrip},
    {"sync", case_sync},
    {"suspend", case_suspend},
    {"cancel", case_cancel},
    {"two-clients", case_two_clients},
    {"dictconn", case_dictconn},
    {"activate", case_activate},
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
            printf("C174 %s: CRASH sig=%d\n", checks[i].name,
                WTERMSIG(st));
    }
    printf("C174-END cases=%zu\n", sizeof(checks) / sizeof(checks[0]));
    return 0;
}
