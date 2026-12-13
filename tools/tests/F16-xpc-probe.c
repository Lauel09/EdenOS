// SPDX-License-Identifier: BSD-2-Clause
#include <dispatch/dispatch.h>
#include <mach/mach.h>
#include <mach/notify.h>
#include <mach/task.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <xpc/xpc.h>

extern mach_port_t mach_reply_port(void);
extern kern_return_t bootstrap_look_up(mach_port_t bp, const char *service_name, mach_port_t *sp);
extern kern_return_t bootstrap_look_up_per_user(mach_port_t bp, const char *service_name, unsigned int target_user, mach_port_t *sp);
extern xpc_endpoint_t xpc_endpoint_create_bs_from_port(mach_port_t port);

static const char *g_svc = "com.apple.distributed_notifications@Uv3";
static volatile int g_delivered = 0;

static int g_plain = 0;

static void self_no_sender_test(void) {
    mach_port_t p = MACH_PORT_NULL, prev = MACH_PORT_NULL;
    kern_return_t kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p);
    if (kr != KERN_SUCCESS) { printf("SELFTEST alloc kr=%d\n", kr); fflush(stdout); return; }
    kr = mach_port_insert_right(mach_task_self(), p, p, MACH_MSG_TYPE_MAKE_SEND);
    mach_port_t notify = mach_reply_port();
    kern_return_t reqkr = mach_port_request_notification(mach_task_self(), p,
        MACH_NOTIFY_NO_SENDERS, 0, notify, MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
    kern_return_t dkr = mach_port_mod_refs(mach_task_self(), p, MACH_PORT_RIGHT_SEND, -1);
    char buf[256];
    mach_msg_header_t *mh = (mach_msg_header_t *)buf;
    mh->msgh_size = sizeof(buf);
    mh->msgh_local_port = notify;
    kern_return_t mkr = mach_msg(mh, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(buf), notify,
        1000, MACH_PORT_NULL);
    printf("SELFTEST-NOSENDER allocins=%d reqkr=%d dropkr=%d recvkr=%d msgid=%d\n", kr, reqkr, dkr, mkr,
           mkr == KERN_SUCCESS ? (int)mh->msgh_id : -1);
    fflush(stdout);
    if (mkr == KERN_SUCCESS) mach_msg_destroy(mh);
}

static xpc_connection_t connect_svc(dispatch_queue_t q) {
    if (g_plain) {
        xpc_connection_t c = xpc_connection_create_mach_service(g_svc, q, 0);
        if (c) xpc_connection_set_target_queue(c, q);
        return c;
    }
    mach_port_t bp = MACH_PORT_NULL, svc = MACH_PORT_NULL;
    xpc_connection_t conn = NULL;
    if (task_get_special_port(mach_task_self(), TASK_BOOTSTRAP_PORT, &bp) == KERN_SUCCESS) {
        if (bootstrap_look_up(bp, g_svc, &svc) != KERN_SUCCESS) svc = MACH_PORT_NULL;
        if (svc == MACH_PORT_NULL && bootstrap_look_up_per_user(bp, g_svc, getuid(), &svc) != KERN_SUCCESS) svc = MACH_PORT_NULL;
    }
    if (svc != MACH_PORT_NULL) {
        mach_port_type_t ptype = 0;
        kern_return_t tkr = mach_port_type(mach_task_self(), svc, &ptype);
        natural_t srefs = 0;
        kern_return_t rkr = mach_port_get_refs(mach_task_self(), svc, MACH_PORT_RIGHT_SEND, &srefs);
        printf("SVC-PORT name=0x%x typekr=%d types=0x%x sendrefs=%u refkr=%d\n", svc, tkr, ptype, srefs, rkr); fflush(stdout);
        /* Raw kernel check: ask for a NO_SENDER (and DEAD_NAME) notification
         * on the service port and wait 1s each. Immediate notification =>
         * kernel sees zero senders / dead name right now. Notify port needs
         * its own SEND right first (r12: reqkr=17 INVALID_RIGHT without). */
        for (int variant = 0; variant < 2; variant++) {
            mach_port_t notify = mach_reply_port(), prev = MACH_PORT_NULL;
            kern_return_t nkr = mach_port_request_notification(mach_task_self(), svc,
                variant == 0 ? MACH_NOTIFY_NO_SENDERS : MACH_NOTIFY_DEAD_NAME, 0, notify,
                MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
            char buf[256];
            mach_msg_header_t *mh = (mach_msg_header_t *)buf;
            mh->msgh_size = sizeof(buf);
            mh->msgh_local_port = notify;
            kern_return_t mkr = mach_msg(mh, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(buf), notify,
                1000, MACH_PORT_NULL);
            printf("NOSENDER-TEST v=%d reqkr=%d recvkr=%d msgid=%d\n", variant, nkr, mkr,
                   mkr == KERN_SUCCESS ? (int)mh->msgh_id : -1);
            fflush(stdout);
            if (mkr == KERN_SUCCESS) mach_msg_destroy(mh);
            if (prev != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), prev);
        }
        /* Keep the port name: it is the connection's remote port (see
         * F16CFDistClient.c); deallocating it invalidates the destination. */
        xpc_endpoint_t ep = xpc_endpoint_create_bs_from_port(svc);
        if (ep) { conn = xpc_connection_create_from_endpoint(ep); xpc_release(ep); }
    }
    if (!conn) conn = xpc_connection_create_mach_service(g_svc, q, 0);
    if (conn) xpc_connection_set_target_queue(conn, q);
    return conn;
}

static void dump_dict(xpc_object_t d) {
    xpc_dictionary_apply(d, ^bool(const char *k, xpc_object_t v) {
        xpc_type_t t = xpc_get_type(v);
        if (t == XPC_TYPE_STRING) printf("  %s=str:%s\n", k, xpc_string_get_string_ptr(v));
        else if (t == XPC_TYPE_INT64) printf("  %s=i64:%lld\n", k, (long long)xpc_int64_get_value(v));
        else if (t == XPC_TYPE_UINT64) printf("  %s=u64:%llu\n", k, (unsigned long long)xpc_uint64_get_value(v));
        else if (t == XPC_TYPE_DATA) printf("  %s=data:%zu\n", k, xpc_data_get_length(v));
        else printf("  %s=type:other\n", k);
        fflush(stdout);
        return true;
    });
}

static mach_port_t g_srctest_port = MACH_PORT_NULL;
static void srctest_handler(void) {
    char buf[256];
    mach_msg_header_t *mh = (mach_msg_header_t *)buf;
    mh->msgh_size = sizeof(buf);
    mh->msgh_local_port = g_srctest_port;
    kern_return_t mkr = mach_msg(mh, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(buf),
        g_srctest_port, 100, MACH_PORT_NULL);
    printf("SRCTEST-FIRED recvkr=%d msgid=%d size=%d\n", mkr,
           mkr == KERN_SUCCESS ? (int)mh->msgh_id : -1,
           mkr == KERN_SUCCESS ? (int)mh->msgh_size : -1);
    fflush(stdout);
    if (mkr == KERN_SUCCESS) mach_msg_destroy(mh);
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "srctest") == 0) {
        self_no_sender_test();
        mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &g_srctest_port);
        mach_port_insert_right(mach_task_self(), g_srctest_port, g_srctest_port, MACH_MSG_TYPE_MAKE_SEND);
        dispatch_queue_t q = dispatch_queue_create("com.eden.f16srctest", DISPATCH_QUEUE_SERIAL);
        dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_MACH_RECV,
            (uintptr_t)g_srctest_port, 0, q);
        dispatch_source_set_event_handler(src, ^{ srctest_handler(); });
        dispatch_source_set_cancel_handler(src, ^{
            printf("SRCTEST-CANCELLED\n"); fflush(stdout);
        });
        dispatch_resume(src);
        printf("SRCTEST-RESUMED\n"); fflush(stdout);
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 1500 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
            printf("SRCTEST-DONE\n"); fflush(stdout);
            _exit(0);
        });
        dispatch_main();
        return 0;
    }
    if (argc > 1 && strcmp(argv[1], "obsloop") == 0) {
        dispatch_queue_t q = dispatch_queue_create("com.eden.f16obsloop", DISPATCH_QUEUE_SERIAL);
        xpc_connection_t a = connect_svc(q);
        printf("CONN-A %s\n", a ? "ok" : "null"); fflush(stdout);
        if (!a) return 2;
        xpc_connection_set_event_handler(a, ^(xpc_object_t ev) {
            if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY) {
                const char *op = xpc_dictionary_get_string(ev, "op");
                printf("A-EVENT op=%s\n", op ? op : "(null)"); fflush(stdout);
                if (op && strcmp(op, "deliver") == 0) g_delivered = 1;
            } else {
                const char *d = xpc_dictionary_get_string(ev, XPC_ERROR_KEY_DESCRIPTION);
                printf("A-ERROR %s\n", d ? d : "?"); fflush(stdout);
            }
        });
        xpc_connection_resume(a);
        xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
        xpc_dictionary_set_string(m, "op", "register");
        xpc_dictionary_set_string(m, "name", "com.eden.f16probe.Notification");
        xpc_dictionary_set_uint64(m, "suspension", 4);
        xpc_connection_send_message_with_reply(a, m, q, ^(xpc_object_t r) {
            if (xpc_get_type(r) == XPC_TYPE_DICTIONARY)
                printf("REG-REPLY status=%lld token=%llu\n",
                       (long long)xpc_dictionary_get_int64(r, "status"),
                       (unsigned long long)xpc_dictionary_get_uint64(r, "token"));
            else
                printf("REG-REPLY-ERROR\n");
            fflush(stdout);
        });
        xpc_release(m);
        xpc_connection_t b = connect_svc(q);
        printf("CONN-B %s\n", b ? "ok" : "null"); fflush(stdout);
        if (b) {
            xpc_connection_set_event_handler(b, ^(xpc_object_t ev) {
                const char *d = xpc_dictionary_get_string(ev, XPC_ERROR_KEY_DESCRIPTION);
                printf("B-EVENT %s\n", d ? d : "dict"); fflush(stdout);
            });
            xpc_connection_resume(b);
            xpc_object_t p = xpc_dictionary_create(NULL, NULL, 0);
            xpc_dictionary_set_string(p, "op", "post");
            xpc_dictionary_set_string(p, "name", "com.eden.f16probe.Notification");
            xpc_dictionary_set_string(p, "object", "com.eden.f16poster");
            const char *ui = "x";
            xpc_dictionary_set_data(p, "userinfo", ui, 1);
            xpc_dictionary_set_uint64(p, "options", 1);
            xpc_connection_send_message_with_reply(b, p, q, ^(xpc_object_t r) {
                if (xpc_get_type(r) == XPC_TYPE_DICTIONARY)
                    printf("POST-REPLY status=%lld delivered=%llu\n",
                           (long long)xpc_dictionary_get_int64(r, "status"),
                           (unsigned long long)xpc_dictionary_get_uint64(r, "delivered"));
                else
                    printf("POST-REPLY-ERROR\n");
                fflush(stdout);
            });
            xpc_release(p);
        }
        double deadline = CFAbsoluteTimeGetCurrent() + 4.0;
        while (!g_delivered && CFAbsoluteTimeGetCurrent() < deadline)
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.2, true);
        printf("XPROBE-DONE delivered=%d\n", g_delivered);
        return g_delivered ? 0 : 3;
    }
    if (argc > 1 && strcmp(argv[1], "daemon") == 0)
        g_svc = "com.apple.distributed_notifications@1v3";
    if (argc > 1 && strcmp(argv[1], "plain") == 0) {
        g_svc = "com.apple.distributed_notifications@1v3";
        g_plain = 1;
    }
    self_no_sender_test();
    dispatch_queue_t q = dispatch_queue_create("com.eden.f16xpc", DISPATCH_QUEUE_SERIAL);
    xpc_connection_t a = connect_svc(q);
    printf("CONN-A %s\n", a ? "ok" : "null"); fflush(stdout);
    if (!a) return 2;
    xpc_connection_set_event_handler(a, ^(xpc_object_t ev) {
        if (xpc_get_type(ev) == XPC_TYPE_DICTIONARY) {
            const char *op = xpc_dictionary_get_string(ev, "op");
            if (op && strcmp(op, "deliver") == 0) {
                printf("DELIVER-EVENT\n"); dump_dict(ev); fflush(stdout);
                g_delivered = 1;
            } else {
                printf("A-EVENT other\n"); dump_dict(ev); fflush(stdout);
            }
        } else {
            const char *d = xpc_dictionary_get_string(ev, XPC_ERROR_KEY_DESCRIPTION);
            printf("A-ERROR %s\n", d ? d : "?"); fflush(stdout);
        }
    });
    xpc_connection_resume(a);
    printf("RESUMED-A\n"); fflush(stdout);
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 300 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
        printf("ALIVE-300MS delivered=%d\n", g_delivered ? 1 : 0); fflush(stdout);
    });

    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 500 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
        printf("SENDING-REG\n"); fflush(stdout);
        xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
        xpc_dictionary_set_string(m, "op", "register");
        xpc_dictionary_set_string(m, "name", "com.eden.f16probe.Notification");
        xpc_dictionary_set_uint64(m, "suspension", 4);
        xpc_connection_send_message_with_reply(a, m, q, ^(xpc_object_t r) {
            if (xpc_get_type(r) == XPC_TYPE_DICTIONARY) {
                printf("REG-REPLY status=%lld token=%llu\n",
                       (long long)xpc_dictionary_get_int64(r, "status"),
                       (unsigned long long)xpc_dictionary_get_uint64(r, "token"));
            } else {
                const char *d = xpc_dictionary_get_string(r, XPC_ERROR_KEY_DESCRIPTION);
                printf("REG-REPLY-ERROR %s\n", d ? d : "?");
            }
            fflush(stdout);
        });
        xpc_release(m);
    });

    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 1000 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
        xpc_connection_t b = connect_svc(q);
        printf("CONN-B %s\n", b ? "ok" : "null"); fflush(stdout);
        if (!b) return;
        xpc_connection_set_event_handler(b, ^(xpc_object_t ev) {
            const char *d = xpc_dictionary_get_string(ev, XPC_ERROR_KEY_DESCRIPTION);
            printf("B-ERROR %s\n", d ? d : "?"); fflush(stdout);
        });
        xpc_connection_resume(b);
        xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
        xpc_dictionary_set_string(m, "op", "post");
        xpc_dictionary_set_string(m, "name", "com.eden.f16probe.Notification");
        xpc_dictionary_set_string(m, "object", "com.eden.f16poster");
        const char *ui = "x";
        xpc_dictionary_set_data(m, "userinfo", ui, 1);
        xpc_dictionary_set_uint64(m, "options", 1);
        xpc_connection_send_message_with_reply(b, m, q, ^(xpc_object_t r) {
            if (xpc_get_type(r) == XPC_TYPE_DICTIONARY) {
                printf("POST-REPLY status=%lld delivered=%llu queued=%llu\n",
                       (long long)xpc_dictionary_get_int64(r, "status"),
                       (unsigned long long)xpc_dictionary_get_uint64(r, "delivered"),
                       (unsigned long long)xpc_dictionary_get_uint64(r, "queued"));
            } else {
                const char *d = xpc_dictionary_get_string(r, XPC_ERROR_KEY_DESCRIPTION);
                printf("POST-REPLY-ERROR %s\n", d ? d : "?");
            }
            fflush(stdout);
        });
        xpc_release(m);
    });

    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 4000 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
        printf("XPROBE-DONE delivered=%d\n", g_delivered ? 1 : 0);
        fflush(stdout);
        _exit(g_delivered ? 0 : 3);
    });
    dispatch_main();
    return 0;
}
