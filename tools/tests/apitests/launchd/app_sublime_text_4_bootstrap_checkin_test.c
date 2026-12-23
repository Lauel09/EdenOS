/* SPDX-License-Identifier: MPL-2.0
 * app_sublime_text_4_bootstrap_checkin_test.c
 *
 * Differential parity probe for APP-SUBLIME-TEXT-4:
 *   Restores macOS dynamic bootstrap_check_in() registration in launchd
 *   (required by Chromium Crashpad crash_handler used by Sublime Text 4215).
 *
 * Emits deterministic `CHECK <key>: <value>` lines for diff-oracle.sh.
 */
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <sys/wait.h>

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_fails = 0;

static void emit_check(const char *key, int ok, const char *val) {
    printf("CHECK %s: %s\n", key, val);
    if (!ok) {
        fprintf(stderr, "FAIL: %s -> %s\n", key, val);
        g_fails++;
    }
}

struct handshake_req {
    mach_msg_header_t hdr;
    uint32_t magic;
    uint32_t token;
};

struct handshake_rep {
    mach_msg_header_t hdr;
    uint32_t magic;
    uint32_t token;
    mach_msg_trailer_t trailer;
};

static int wait_until_unknown(const char *svc) {
    int attempt;
    for (attempt = 0; attempt < 100; attempt++) {
        mach_port_t p = MACH_PORT_NULL;
        kern_return_t kr = bootstrap_look_up(bootstrap_port, svc, &p);
        if (p != MACH_PORT_NULL)
            mach_port_deallocate(mach_task_self(), p);
        if (kr == BOOTSTRAP_UNKNOWN_SERVICE)
            return kr;
        usleep(20000);
    }
    mach_port_t p = MACH_PORT_NULL;
    kern_return_t kr = bootstrap_look_up(bootstrap_port, svc, &p);
    if (p != MACH_PORT_NULL)
        mach_port_deallocate(mach_task_self(), p);
    return kr;
}

int main(void) {
    pid_t me = getpid();
    uint32_t rand_tag = arc4random();
    char crashpad_svc[128];
    char child_svc[128];
    char unknown_svc[128];
    char val[128];

    snprintf(crashpad_svc, sizeof(crashpad_svc), "org.chromium.crashpad.child_port_handshake.%d.%u",
             (int)me, rand_tag);
    snprintf(child_svc, sizeof(child_svc), "org.chromium.crashpad.child_exit_test.%d.%u", (int)me,
             rand_tag);
    snprintf(unknown_svc, sizeof(unknown_svc), "com.eden.app_sublime_text_4.nonexistent.%d.%u",
             (int)me, rand_tag);

    /* 1. Unregistered dynamic bootstrap_check_in (Crashpad handshake name). */
    mach_port_t srv_port = MACH_PORT_NULL;
    kern_return_t kr = bootstrap_check_in(bootstrap_port, crashpad_svc, &srv_port);
    mach_port_type_t ptype = 0;
    kern_return_t kr_type = KERN_FAILURE;
    if (srv_port != MACH_PORT_NULL)
        kr_type = mach_port_type(mach_task_self(), srv_port, &ptype);
    int has_recv = (kr_type == KERN_SUCCESS && (ptype & MACH_PORT_TYPE_RECEIVE) != 0);
    snprintf(val, sizeof(val), "kr=%d has_recv=%d", kr, has_recv);
    emit_check("checkin_unregistered_crashpad", kr == BOOTSTRAP_SUCCESS && has_recv, val);

    /* 2. Duplicate bootstrap_check_in on same service -> SERVICE_ACTIVE (1103). */
    mach_port_t dup_port = MACH_PORT_NULL;
    kern_return_t kr_dup = bootstrap_check_in(bootstrap_port, crashpad_svc, &dup_port);
    if (dup_port != MACH_PORT_NULL)
        mach_port_deallocate(mach_task_self(), dup_port);
    snprintf(val, sizeof(val), "kr=%d", kr_dup);
    emit_check("checkin_duplicate_active", kr_dup == BOOTSTRAP_SERVICE_ACTIVE, val);

    /* 3. Child process bootstrap_look_up + Mach message round-trip handshake. */
    int child_lookup_ok = 0;
    int msg_roundtrip_ok = 0;
    if (kr == BOOTSTRAP_SUCCESS && has_recv) {
        pid_t cpid = fork();
        if (cpid == 0) {
            mach_port_t send_port = MACH_PORT_NULL;
            kern_return_t ckr = bootstrap_look_up(bootstrap_port, crashpad_svc, &send_port);
            if (ckr != BOOTSTRAP_SUCCESS || send_port == MACH_PORT_NULL)
                _exit(10);

            mach_port_t reply_port = MACH_PORT_NULL;
            if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply_port) !=
                KERN_SUCCESS)
                _exit(11);

            union {
                struct handshake_req req;
                struct handshake_rep rep;
            } msg;
            memset(&msg, 0, sizeof(msg));
            msg.req.hdr.msgh_bits =
                MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
            msg.req.hdr.msgh_size = sizeof(msg.req);
            msg.req.hdr.msgh_remote_port = send_port;
            msg.req.hdr.msgh_local_port = reply_port;
            msg.req.hdr.msgh_id = 0x4242;
            msg.req.magic = 0xC4A549ADu;
            msg.req.token = 0x13572468u;

            kern_return_t mkr =
                mach_msg(&msg.req.hdr, MACH_SEND_MSG | MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                         sizeof(msg.req), sizeof(msg.rep), reply_port, 5000, MACH_PORT_NULL);
            mach_port_mod_refs(mach_task_self(), reply_port, MACH_PORT_RIGHT_RECEIVE, -1);
            mach_port_deallocate(mach_task_self(), send_port);
            if (mkr != KERN_SUCCESS || msg.rep.hdr.msgh_id != 0x4243 ||
                msg.rep.magic != 0xA5A55A5Au || msg.rep.token != (0x13572468u ^ 0xFFFFFFFFu))
                _exit(12);
            _exit(0);
        }
        /* Wait — handle cleanly: let's receive and reply in parent. */
        if (cpid > 0) {
            struct handshake_rep rcv;
            memset(&rcv, 0, sizeof(rcv));
            kern_return_t rkr = mach_msg(&rcv.hdr, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rcv),
                                         srv_port, 5000, MACH_PORT_NULL);
            if (rkr == KERN_SUCCESS && rcv.hdr.msgh_id == 0x4242 && rcv.magic == 0xC4A549ADu &&
                rcv.token == 0x13572468u) {
                child_lookup_ok = 1;
                struct handshake_req ack;
                memset(&ack, 0, sizeof(ack));
                ack.hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
                ack.hdr.msgh_size = sizeof(ack);
                ack.hdr.msgh_remote_port = rcv.hdr.msgh_remote_port;
                ack.hdr.msgh_local_port = MACH_PORT_NULL;
                ack.hdr.msgh_id = 0x4243;
                ack.magic = 0xA5A55A5Au;
                ack.token = rcv.token ^ 0xFFFFFFFFu;
                kern_return_t skr = mach_msg(&ack.hdr, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                             sizeof(ack), 0, MACH_PORT_NULL, 5000, MACH_PORT_NULL);
                if (skr == KERN_SUCCESS)
                    msg_roundtrip_ok = 1;
            }
            int st = 0;
            (void)waitpid(cpid, &st, 0);
            if (!WIFEXITED(st) || WEXITSTATUS(st) != 0)
                msg_roundtrip_ok = 0;
        }
    }
    snprintf(val, sizeof(val), "lookup=%d roundtrip=%d", child_lookup_ok, msg_roundtrip_ok);
    emit_check("child_lookup_and_mach_handshake", child_lookup_ok == 1 && msg_roundtrip_ok == 1,
               val);

    /* 4. Teardown on receive right destruction + clean re-check-in. */
    if (srv_port != MACH_PORT_NULL) {
        mach_port_mod_refs(mach_task_self(), srv_port, MACH_PORT_RIGHT_RECEIVE, -1);
        srv_port = MACH_PORT_NULL;
    }
    kern_return_t kr_after_destroy = wait_until_unknown(crashpad_svc);
    snprintf(val, sizeof(val), "kr=%d", kr_after_destroy);
    emit_check("teardown_after_port_destroy", kr_after_destroy == BOOTSTRAP_UNKNOWN_SERVICE, val);

    mach_port_t re_port = MACH_PORT_NULL;
    kern_return_t kr_re = bootstrap_check_in(bootstrap_port, crashpad_svc, &re_port);
    if (re_port != MACH_PORT_NULL)
        mach_port_mod_refs(mach_task_self(), re_port, MACH_PORT_RIGHT_RECEIVE, -1);
    snprintf(val, sizeof(val), "kr=%d", kr_re);
    emit_check("recheckin_after_destroy", kr_re == BOOTSTRAP_SUCCESS, val);

    /* 5. Peer hijack + teardown when owning anonymous child exits. */
    int p_ready[2] = {-1, -1};
    int p_go[2] = {-1, -1};
    int child_exit_lookup_before = 0;
    kern_return_t kr_peer_hijack = KERN_FAILURE;
    kern_return_t kr_after_exit = KERN_FAILURE;
    if (pipe(p_ready) == 0 && pipe(p_go) == 0) {
        pid_t c2 = fork();
        if (c2 == 0) {
            close(p_ready[0]);
            close(p_go[1]);
            mach_port_t cp = MACH_PORT_NULL;
            kern_return_t ckr = bootstrap_check_in(bootstrap_port, child_svc, &cp);
            char ok = (ckr == BOOTSTRAP_SUCCESS && cp != MACH_PORT_NULL) ? '1' : '0';
            (void)write(p_ready[1], &ok, 1);
            char go = 0;
            (void)read(p_go[0], &go, 1);
            /* Exit without explicitly destroying port to verify kernel/launchd cleanup. */
            _exit(ok == '1' ? 0 : 1);
        } else if (c2 > 0) {
            close(p_ready[1]);
            close(p_go[0]);
            char ok = '0';
            if (read(p_ready[0], &ok, 1) == 1 && ok == '1') {
                mach_port_t lp = MACH_PORT_NULL;
                kern_return_t lkr = bootstrap_look_up(bootstrap_port, child_svc, &lp);
                if (lkr == BOOTSTRAP_SUCCESS && lp != MACH_PORT_NULL) {
                    child_exit_lookup_before = 1;
                    mach_port_deallocate(mach_task_self(), lp);
                }
                mach_port_t hp = MACH_PORT_NULL;
                kr_peer_hijack = bootstrap_check_in(bootstrap_port, child_svc, &hp);
                if (hp != MACH_PORT_NULL)
                    mach_port_deallocate(mach_task_self(), hp);
            }
            char go = 'x';
            (void)write(p_go[1], &go, 1);
            close(p_ready[0]);
            close(p_go[1]);
            int st = 0;
            (void)waitpid(c2, &st, 0);
            kr_after_exit = wait_until_unknown(child_svc);
        }
    }
    snprintf(val, sizeof(val), "kr=%d", kr_peer_hijack);
    emit_check("checkin_hijack_peer_dynamic", kr_peer_hijack == BOOTSTRAP_NOT_PRIVILEGED, val);
    snprintf(val, sizeof(val), "before=%d after_kr=%d", child_exit_lookup_before, kr_after_exit);
    emit_check("teardown_after_child_exit",
               child_exit_lookup_before == 1 && kr_after_exit == BOOTSTRAP_UNKNOWN_SERVICE, val);

    /* 6. Lookup of unknown service -> BOOTSTRAP_UNKNOWN_SERVICE (1102). */
    mach_port_t unk_port = MACH_PORT_NULL;
    kern_return_t kr_unk = bootstrap_look_up(bootstrap_port, unknown_svc, &unk_port);
    if (unk_port != MACH_PORT_NULL)
        mach_port_deallocate(mach_task_self(), unk_port);
    snprintf(val, sizeof(val), "kr=%d", kr_unk);
    emit_check("lookup_unknown_service", kr_unk == BOOTSTRAP_UNKNOWN_SERVICE, val);

    printf("FAILS=%d\n", g_fails);
    printf("APP-SUBLIME-TEXT-4-PROBE-DONE\n");
    return g_fails ? 1 : 0;
}
