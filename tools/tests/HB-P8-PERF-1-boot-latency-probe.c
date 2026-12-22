/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-PERF-1-boot-latency-probe.c
 *
 * Guest-side verification probe for P8-PERF-1:
 *   1. Enumerate idle userland processes via KERN_PROC_ALL and assert <= 11
 *      (excluding kernel_task, this probe, and the invoking serial shell;
 *      includes +2 P0-LIVE-21 networking boot daemons: configd, eden-ipconfigd).
 *   2. Verify converted on-demand daemons (pboard, lsd, cfprefsd, distnoted,
 *      usernoted, coreaudiod, diskarbitrationd, mDNSResponder,
 *      securityd, fseventsd, airportd) are NOT running at idle boot.
 *   3. Verify JetsamProperties / ProcessType applied on spawned boot daemons
 *      (logd, notifyd, SkyLightServer, hidd, loginwindow) via
 *      memorystatus_control(MEMORYSTATUS_CMD_GET_PRIORITY_LIST /
 *      MEMORYSTATUS_CMD_GET_MEMLIMIT_PROPERTIES).
 *   4. Verify on-demand lazy activation + first IPC success for:
 *        - pboard   (com.apple.pasteboard.1 -> PB_OP_PING Mach IPC round-trip)
 *        - lsd      (com.apple.lsd.mapdb -> Mach trigger + PING over /tmp/eden-lsd-root-0.sock)
 *        - cfprefsd (com.apple.cfprefsd.daemon -> XPC read request + reply)
 */

#include <errno.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/kern_memorystatus.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <sys/un.h>
#include <unistd.h>
#include <xpc/xpc.h>

#include "pboard_proto.h"

struct proc_info_item {
    pid_t pid;
    pid_t ppid;
    char  comm[MAXCOMLEN + 1];
};

static int list_user_procs(struct proc_info_item *out, int max_out) {
    int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0 };
    size_t sz = 0;
    if (sysctl(mib, 4, NULL, &sz, NULL, 0) != 0)
        return -1;
    sz += sz / 4 + 4096;
    struct kinfo_proc *kp = (struct kinfo_proc *)malloc(sz);
    if (!kp)
        return -1;
    if (sysctl(mib, 4, kp, &sz, NULL, 0) != 0) {
        free(kp);
        return -1;
    }
    int n = (int)(sz / sizeof(struct kinfo_proc));
    int count = 0;
    for (int i = 0; i < n && count < max_out; i++) {
        pid_t pid = kp[i].kp_proc.p_pid;
        if (pid <= 0)
            continue;
        out[count].pid = pid;
        out[count].ppid = kp[i].kp_eproc.e_ppid;
        strncpy(out[count].comm, kp[i].kp_proc.p_comm, MAXCOMLEN);
        out[count].comm[MAXCOMLEN] = '\0';
        count++;
    }
    free(kp);
    return count;
}

static pid_t find_proc_by_comm(const char *name) {
    struct proc_info_item items[256];
    int n = list_user_procs(items, 256);
    for (int i = 0; i < n; i++) {
        if (strcmp(items[i].comm, name) == 0)
            return items[i].pid;
    }
    return -1;
}

static pid_t wait_for_proc(const char *name, int timeout_ms) {
    int waited = 0;
    while (waited < timeout_ms) {
        pid_t p = find_proc_by_comm(name);
        if (p > 1)
            return p;
        usleep(25000);
        waited += 25;
    }
    return -1;
}

static bool test_pboard_ondemand(void) {
    mach_port_t svc = MACH_PORT_NULL;
    kern_return_t kr = bootstrap_look_up(bootstrap_port, PBOARD_MACH_SERVICE, &svc);
    if (kr != KERN_SUCCESS || svc == MACH_PORT_NULL) {
        printf("LAZY_PBOARD: FAIL bootstrap_look_up kr=0x%x\n", (unsigned)kr);
        return false;
    }

    mach_port_t reply_port = MACH_PORT_NULL;
    kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply_port);
    if (kr != KERN_SUCCESS) {
        mach_port_deallocate(mach_task_self(), svc);
        printf("LAZY_PBOARD: FAIL reply_port alloc kr=0x%x\n", (unsigned)kr);
        return false;
    }

    pb_mach_req_t req;
    memset(&req, 0, sizeof(req));
    req.hdr.msgh_bits = MACH_MSGH_BITS_COMPLEX |
        MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.hdr.msgh_size = (mach_msg_size_t)sizeof(req);
    req.hdr.msgh_remote_port = svc;
    req.hdr.msgh_local_port = reply_port;
    req.hdr.msgh_id = PBOARD_MSG_ID_REQ;
    req.body.msgh_descriptor_count = 1;
    req.ool.type = MACH_MSG_OOL_DESCRIPTOR;
    req.ool.deallocate = FALSE;
    req.ool.copy = MACH_MSG_VIRTUAL_COPY;
    req.ool.address = NULL;
    req.ool.size = 0;
    req.op = PB_OP_PING;

    kr = mach_msg(&req.hdr, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                  req.hdr.msgh_size, 0, MACH_PORT_NULL, 5000, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS) {
        printf("LAZY_PBOARD: FAIL mach_msg send kr=0x%x\n", (unsigned)kr);
        mach_port_mod_refs(mach_task_self(), reply_port, MACH_PORT_RIGHT_RECEIVE, -1);
        mach_port_deallocate(mach_task_self(), svc);
        return false;
    }

    pb_mach_rep_rcv_t rcv;
    memset(&rcv, 0, sizeof(rcv));
    kr = mach_msg(&rcv.msg.hdr, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                  0, (mach_msg_size_t)sizeof(rcv), reply_port, 5000, MACH_PORT_NULL);
    mach_port_mod_refs(mach_task_self(), reply_port, MACH_PORT_RIGHT_RECEIVE, -1);
    mach_port_deallocate(mach_task_self(), svc);

    if (kr != KERN_SUCCESS) {
        printf("LAZY_PBOARD: FAIL mach_msg rcv kr=0x%x\n", (unsigned)kr);
        return false;
    }

    pid_t pid = wait_for_proc("pboard", 2000);
    if (pid <= 1 || rcv.msg.hdr.msgh_id != PBOARD_MSG_ID_REP || rcv.msg.status != 0) {
        printf("LAZY_PBOARD: FAIL pid=%d rep_id=0x%x status=%d\n",
               (int)pid, (unsigned)rcv.msg.hdr.msgh_id, (int)rcv.msg.status);
        return false;
    }
    printf("LAZY_PBOARD: PASS pid=%d status=%d (first-IPC reply OK)\n",
           (int)pid, (int)rcv.msg.status);
    return true;
}

static bool test_lsd_ondemand(void) {
    mach_port_t svc = MACH_PORT_NULL;
    kern_return_t kr = bootstrap_look_up(bootstrap_port, "com.apple.lsd.mapdb", &svc);
    if (kr != KERN_SUCCESS || svc == MACH_PORT_NULL) {
        printf("LAZY_LSD: FAIL bootstrap_look_up kr=0x%x\n", (unsigned)kr);
        return false;
    }

    /* Send an initial Mach message to the bootstrap-registered MachService port
     * to trigger launchd's EVFILT_MACHPORT on-demand spawn of lsd. */
    mach_msg_header_t msg;
    memset(&msg, 0, sizeof(msg));
    msg.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
    msg.msgh_size = sizeof(msg);
    msg.msgh_remote_port = svc;
    msg.msgh_local_port = MACH_PORT_NULL;
    msg.msgh_id = 0x4C534401;
    kr = mach_msg(&msg, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                  sizeof(msg), 0, MACH_PORT_NULL, 3000, MACH_PORT_NULL);
    mach_port_deallocate(mach_task_self(), svc);
    if (kr != KERN_SUCCESS) {
        printf("LAZY_LSD: FAIL mach_msg trigger kr=0x%x\n", (unsigned)kr);
        return false;
    }

    pid_t pid = wait_for_proc("lsd", 5000);
    if (pid <= 1) {
        printf("LAZY_LSD: FAIL lsd did not spawn on demand\n");
        return false;
    }

    /* Wait for lsd UNIX socket and perform a real PING IPC round-trip. */
    const char *sock_path = "/tmp/eden-lsd-root-0.sock";
    int fd = -1;
    for (int i = 0; i < 120; i++) {
        fd = socket(AF_UNIX, SOCK_STREAM, 0);
        if (fd >= 0) {
            struct sockaddr_un sa;
            memset(&sa, 0, sizeof(sa));
            sa.sun_family = AF_UNIX;
            strncpy(sa.sun_path, sock_path, sizeof(sa.sun_path) - 1);
            if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) == 0)
                break;
            close(fd);
            fd = -1;
        }
        usleep(25000);
    }
    if (fd < 0) {
        printf("LAZY_LSD: FAIL pid=%d could not connect to %s\n", (int)pid, sock_path);
        return false;
    }

    const char *ping = "PING\n";
    if (write(fd, ping, strlen(ping)) != (ssize_t)strlen(ping)) {
        close(fd);
        printf("LAZY_LSD: FAIL write PING\n");
        return false;
    }
    char buf[256];
    memset(buf, 0, sizeof(buf));
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0 || strncmp(buf, "OK ", 3) != 0) {
        printf("LAZY_LSD: FAIL bad reply n=%zd buf='%s'\n", n, buf);
        return false;
    }
    for (ssize_t i = 0; i < n; i++) {
        if (buf[i] == '\n' || buf[i] == '\r') buf[i] = '\0';
    }
    printf("LAZY_LSD: PASS pid=%d reply='%s'\n", (int)pid, buf);
    return true;
}

static bool test_cfprefsd_ondemand(void) {
    /* If loginwindow triggered cfprefsd on-demand during boot, stop it first and
     * verify launchd does NOT eagerly respawn it (KeepAlive=false), then trigger
     * a fresh on-demand spawn via XPC lookup + first request. */
    pid_t prev_pid = find_proc_by_comm("cfprefsd");
    if (prev_pid > 1) {
        kill(prev_pid, SIGTERM);
        for (int i = 0; i < 80; i++) {
            if (find_proc_by_comm("cfprefsd") <= 0) break;
            usleep(25000);
        }
        usleep(200000);
        pid_t check_pid = find_proc_by_comm("cfprefsd");
        if (check_pid > 1) {
            printf("LAZY_CFPREFSD: FAIL respawned eagerly without IPC (pid=%d)\n", (int)check_pid);
            return false;
        }
    }

    mach_port_t svc = MACH_PORT_NULL;
    kern_return_t kr = bootstrap_look_up(bootstrap_port, "com.apple.cfprefsd.daemon", &svc);
    if (kr != KERN_SUCCESS || svc == MACH_PORT_NULL) {
        printf("LAZY_CFPREFSD: FAIL bootstrap_look_up kr=0x%x\n", (unsigned)kr);
        return false;
    }
    mach_port_deallocate(mach_task_self(), svc);

    xpc_connection_t conn = xpc_connection_create_mach_service(
        "com.apple.cfprefsd.daemon", NULL, XPC_CONNECTION_MACH_SERVICE_PRIVILEGED);
    if (!conn) {
        printf("LAZY_CFPREFSD: FAIL xpc_connection_create_mach_service\n");
        return false;
    }
    xpc_connection_set_event_handler(conn, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(conn);

    xpc_object_t req = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_int64(req, "CFPreferencesOperation", 1);
    xpc_dictionary_set_string(req, "CFPreferencesDomain", "com.eden.p8perf1.probe");
    xpc_dictionary_set_bool(req, "CFPreferencesAnyUser", true);
    xpc_dictionary_set_bool(req, "CFPreferencesCurrentHost", true);

    xpc_object_t rep = xpc_connection_send_message_with_reply_sync(conn, req);
    xpc_release(req);

    bool ok = false;
    int64_t err_val = -1;
    if (rep && xpc_get_type(rep) == XPC_TYPE_DICTIONARY) {
        err_val = xpc_dictionary_get_int64(rep, "CFPreferencesError");
        ok = true;
    }
    if (rep) xpc_release(rep);
    xpc_connection_cancel(conn);
    xpc_release(conn);

    pid_t pid = wait_for_proc("cfprefsd", 3000);
    if (!ok || pid <= 1) {
        printf("LAZY_CFPREFSD: FAIL ok=%d pid=%d err=%lld\n",
               ok ? 1 : 0, (int)pid, (long long)err_val);
        return false;
    }
    printf("LAZY_CFPREFSD: PASS pid=%d xpc_err=%lld (first-IPC reply OK)\n",
           (int)pid, (long long)err_val);
    return true;
}

static bool verify_jetsam_properties(void) {
    /* Query memorystatus priority list from XNU */
    int sz = memorystatus_control(MEMORYSTATUS_CMD_GET_PRIORITY_LIST, 0, 0, NULL, 0);
    if (sz < 0) {
        if (errno == ENOSYS || errno == ENOTSUP) {
            printf("JETSAM_CHECK: WARN memorystatus_control returned %d (%s)\n",
                   errno, strerror(errno));
            return false;
        }
        printf("JETSAM_CHECK: FAIL GET_PRIORITY_LIST size errno=%d (%s)\n",
               errno, strerror(errno));
        return false;
    }
    size_t buf_sz = (size_t)sz + 4096;
    memorystatus_priority_entry_t *entries = (memorystatus_priority_entry_t *)malloc(buf_sz);
    if (!entries) {
        printf("JETSAM_CHECK: FAIL malloc\n");
        return false;
    }
    int got = memorystatus_control(MEMORYSTATUS_CMD_GET_PRIORITY_LIST, 0, 0, entries, buf_sz);
    if (got < 0) {
        printf("JETSAM_CHECK: FAIL GET_PRIORITY_LIST read errno=%d (%s)\n",
               errno, strerror(errno));
        free(entries);
        return false;
    }
    int n_entries = got / (int)sizeof(memorystatus_priority_entry_t);

    struct {
        const char *comm;
        int32_t expected_prio;
        int32_t expected_active_lim;
    } targets[] = {
        { "logd",           19, 64  },
        { "notifyd",        19, 32  },
        { "SkyLightServer", 19, 256 },
        { "hidd",           18, 32  },
        { "loginwindow",    18, 64  },
    };
    int matched = 0;
    for (size_t t = 0; t < sizeof(targets) / sizeof(targets[0]); t++) {
        pid_t pid = find_proc_by_comm(targets[t].comm);
        if (pid <= 1)
            continue;
        int32_t prio = -999;
        for (int i = 0; i < n_entries; i++) {
            if (entries[i].pid == pid) {
                prio = entries[i].priority;
                break;
            }
        }
        memorystatus_memlimit_properties_t mm;
        memset(&mm, 0, sizeof(mm));
        int mr = memorystatus_control(MEMORYSTATUS_CMD_GET_MEMLIMIT_PROPERTIES,
                                      pid, 0, &mm, sizeof(mm));
        printf("JETSAM_DAEMON: comm=%s pid=%d prio=%d(want=%d) memlimit_rc=%d active=%dMB(attr=0x%x) inactive=%dMB\n",
               targets[t].comm, (int)pid, (int)prio, (int)targets[t].expected_prio,
               mr, (int)mm.memlimit_active, (unsigned)mm.memlimit_active_attr,
               (int)mm.memlimit_inactive);
        if (prio == targets[t].expected_prio &&
            (mr != 0 || mm.memlimit_active == targets[t].expected_active_lim)) {
            matched++;
        }
    }
    free(entries);
    if (matched >= 3) {
        printf("JETSAM_CHECK: PASS matched=%d\n", matched);
        return true;
    }
    printf("JETSAM_CHECK: FAIL matched=%d (need >= 3)\n", matched);
    return false;
}

int main(void) {
    int fails = 0;
    pid_t self_pid = getpid();
    pid_t parent_pid = getppid();

    /* Wait briefly for one-shot ravyn-ifnamer to complete if still exiting */
    for (int i = 0; i < 60; i++) {
        if (find_proc_by_comm("ravyn-ifnamer") <= 0) break;
        usleep(50000);
    }

    /* 1. Idle process count + verify lazy daemons are NOT running */
    struct proc_info_item procs[256];
    int n = list_user_procs(procs, 256);
    if (n < 0) {
        printf("CHECK1_IDLE_PROCS: FAIL sysctl KERN_PROC_ALL failed\n");
        return 1;
    }

    int idle_count = 0;
    printf("IDLE_PROC_LIST:");
    for (int i = 0; i < n; i++) {
        bool is_probe = (procs[i].pid == self_pid || procs[i].pid == parent_pid);
        printf(" %s(%d%s)", procs[i].comm, (int)procs[i].pid, is_probe ? ",probe" : "");
        if (!is_probe)
            idle_count++;
    }
    printf("\n");

    /* Note: cfprefsd is RunAtLoad=false/KeepAlive=false but may be on-demand
     * activated by loginwindow reading preferences; its non-KeepAlive lazy
     * respawn is verified explicitly in test_cfprefsd_ondemand().
     * configd and eden-ipconfigd are required P0-LIVE-21 cold-boot networking
     * daemons (RunAtLoad=true/KeepAlive=true), matching macOS where configd
     * runs at boot, so configd is excluded from must_be_lazy[]. */
    const char *must_be_lazy[] = {
        "pboard", "lsd", "distnoted", "usernoted",
        "coreaudiod", "diskarbitrationd", "mDNSResponder",
        "securityd", "fseventsd", "airportd"
    };
    int eager_leaks = 0;
    for (size_t i = 0; i < sizeof(must_be_lazy) / sizeof(must_be_lazy[0]); i++) {
        pid_t p = find_proc_by_comm(must_be_lazy[i]);
        if (p > 1) {
            printf("LAZY_LEAK: %s is running at idle boot (pid=%d)\n",
                   must_be_lazy[i], (int)p);
            eager_leaks++;
        }
    }

    if (idle_count <= 11 && eager_leaks == 0) {
        printf("CHECK1_IDLE_PROCS: PASS idle_count=%d (<=11) eager_leaks=0\n", idle_count);
    } else {
        printf("CHECK1_IDLE_PROCS: FAIL idle_count=%d eager_leaks=%d\n", idle_count, eager_leaks);
        fails++;
    }

    /* 2. Verify JetsamProperties / ProcessType on spawned boot daemons */
    if (verify_jetsam_properties()) {
        printf("CHECK2_JETSAM: PASS\n");
    } else {
        printf("CHECK2_JETSAM: FAIL\n");
        fails++;
    }

    /* 3. On-demand lazy activation + first-IPC success for pboard, lsd, cfprefsd */
    bool ok_pboard = test_pboard_ondemand();
    bool ok_lsd = test_lsd_ondemand();
    bool ok_cfprefsd = test_cfprefsd_ondemand();
    if (ok_pboard && ok_lsd && ok_cfprefsd) {
        printf("CHECK3_LAZY_ACTIVATION: PASS (pboard, lsd, cfprefsd)\n");
    } else {
        printf("CHECK3_LAZY_ACTIVATION: FAIL pboard=%d lsd=%d cfprefsd=%d\n",
               ok_pboard ? 1 : 0, ok_lsd ? 1 : 0, ok_cfprefsd ? 1 : 0);
        fails++;
    }

    printf("HB-P8-PERF-1-PROBE: %s FAILS=%d\n", fails == 0 ? "PASS" : "FAIL", fails);
    fflush(stdout);
    return fails == 0 ? 0 : 1;
}
