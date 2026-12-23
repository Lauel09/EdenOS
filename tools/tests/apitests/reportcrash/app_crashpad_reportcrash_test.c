/* SPDX-License-Identifier: MPL-2.0
 *
 * app_crashpad_reportcrash_test.c:
 * Strictly macOS-clean API oracle & EdenOS guest verification test for
 * com.apple.ReportCrash Mach bootstrap service (Crashpad handoff).
 *
 * Default mode (macOS host oracle & EdenOS guest diff-oracle):
 *   - Verifies bootstrap_look_up(bootstrap_port, "com.apple.ReportCrash", &port)
 *     succeeds with KERN_SUCCESS and yields a valid Mach send right.
 *   - Verifies clean mach_port_deallocate().
 *
 * --forward-exc mode (EdenOS guest only):
 *   - Sends a synthetic 2405 (mach_exception_raise) MIG message to the looked-up
 *     com.apple.ReportCrash port and verifies MIG reply msgh_id == 2505 and
 *     RetCode == KERN_SUCCESS.
 */

#include <mach/exception_types.h>
#include <mach/kern_return.h>
#include <mach/mach.h>
#include <mach/message.h>
#include <mach/ndr.h>
#include <servers/bootstrap.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int g_fails = 0;

static void check(const char *name, int cond) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond) {
        g_fails++;
    }
}

#pragma pack(push, 4)
struct test_exc_raise_req {
    mach_msg_header_t Head;
    mach_msg_body_t msgh_body;
    mach_msg_port_descriptor_t thread;
    mach_msg_port_descriptor_t task;
    NDR_record_t NDR;
    exception_type_t exception;
    mach_msg_type_number_t codeCnt;
    int64_t code[2];
};

struct test_exc_raise_reply {
    mach_msg_header_t Head;
    NDR_record_t NDR;
    kern_return_t RetCode;
    mach_msg_trailer_t trailer;
};
#pragma pack(pop)

static void test_forward_exc(mach_port_t svc_port) {
    mach_port_t reply_port = MACH_PORT_NULL;
    kern_return_t kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply_port);
    check("forward-reply-port-alloc", kr == KERN_SUCCESS && MACH_PORT_VALID(reply_port));
    if (kr != KERN_SUCCESS || !MACH_PORT_VALID(reply_port)) {
        return;
    }

    union {
        struct test_exc_raise_req req;
        struct test_exc_raise_reply rep;
    } msg;
    memset(&msg, 0, sizeof(msg));

    msg.req.Head.msgh_bits = MACH_MSGH_BITS_COMPLEX |
                             MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    msg.req.Head.msgh_size = (mach_msg_size_t)sizeof(struct test_exc_raise_req);
    msg.req.Head.msgh_remote_port = svc_port;
    msg.req.Head.msgh_local_port = reply_port;
    msg.req.Head.msgh_id = 2405;

    msg.req.msgh_body.msgh_descriptor_count = 2;

    mach_port_t self_thread = mach_thread_self();

    msg.req.thread.name = self_thread;
    msg.req.thread.disposition = MACH_MSG_TYPE_COPY_SEND;
    msg.req.thread.type = MACH_MSG_PORT_DESCRIPTOR;

    msg.req.task.name = mach_task_self();
    msg.req.task.disposition = MACH_MSG_TYPE_COPY_SEND;
    msg.req.task.type = MACH_MSG_PORT_DESCRIPTOR;

    msg.req.NDR = NDR_record;
    msg.req.exception = EXC_CRASH;
    msg.req.codeCnt = 2;
    msg.req.code[0] = ((int64_t)SIGABRT << 24) | ((int64_t)EXC_BAD_ACCESS << 20);
    msg.req.code[1] = 0;

    kr = mach_msg(&msg.req.Head, MACH_SEND_MSG | MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                  (mach_msg_size_t)sizeof(struct test_exc_raise_req),
                  (mach_msg_size_t)sizeof(struct test_exc_raise_reply), reply_port, 5000,
                  MACH_PORT_NULL);

    check("forward-2405-mach-msg-ok", kr == KERN_SUCCESS);
    check("forward-2405-reply-id-2505", kr == KERN_SUCCESS && msg.rep.Head.msgh_id == 2505);
    check("forward-2405-retcode-ok", kr == KERN_SUCCESS && msg.rep.RetCode == KERN_SUCCESS);

    check("forward-2405-thread-port-dealloc",
          mach_port_deallocate(mach_task_self(), self_thread) == KERN_SUCCESS);
    (void)mach_port_mod_refs(mach_task_self(), reply_port, MACH_PORT_RIGHT_RECEIVE, -1);
}

int main(int argc, char **argv) {
    bool do_forward = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--forward-exc") == 0) {
            do_forward = true;
        }
    }

    mach_port_t rc_port = MACH_PORT_NULL;
    kern_return_t kr = bootstrap_look_up(bootstrap_port, "com.apple.ReportCrash", &rc_port);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "bootstrap_look_up(com.apple.ReportCrash) failed: kr=%d\n", (int)kr);
    }
    check("bootstrap-lookup-reportcrash-kr", kr == KERN_SUCCESS);
    check("bootstrap-lookup-reportcrash-valid-port", MACH_PORT_VALID(rc_port));

    mach_port_type_t ptype = 0;
    kern_return_t tkr = MACH_PORT_VALID(rc_port) ? mach_port_type(mach_task_self(), rc_port, &ptype)
                                                 : KERN_INVALID_NAME;
    check("reportcrash-port-is-send-right",
          tkr == KERN_SUCCESS && (ptype & MACH_PORT_TYPE_SEND) != 0);

    if (do_forward && MACH_PORT_VALID(rc_port)) {
        test_forward_exc(rc_port);
    }

    kern_return_t dkr = MACH_PORT_VALID(rc_port) ? mach_port_deallocate(mach_task_self(), rc_port)
                                                 : KERN_INVALID_NAME;
    check("reportcrash-port-deallocate-ok", dkr == KERN_SUCCESS);

    if (g_fails == 0) {
        printf("PASS: app_crashpad_reportcrash_test (FAILS=0)\n");
        return 0;
    }
    printf("FAIL: app_crashpad_reportcrash_test (FAILS=%d)\n", g_fails);
    return 1;
}
