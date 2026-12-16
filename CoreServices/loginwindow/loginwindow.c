/* SPDX-License-Identifier: MPL-2.0
 * loginwindow.c -- Minimal EdenOS desktop session launcher (Phase 4 Desktop GUI).
 *
 * Launched as a RunAtLoad LaunchDaemon (com.apple.loginwindow). Checks in
 * com.apple.loginwindow, waits cleanly (bounded timeout) for SkyLightServer's
 * com.apple.CARenderServer endpoint, activates the auto-login desktop session
 * (wallpaper + 26px top menu bar + visible cursor + ready state), records
 * /tmp/loginwindow.ready, and periodically refreshes the menu bar clock
 * without ever blocking boot or hanging if no user interacts.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <signal.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include "../SkyLightServer/CARenderProto.h"

static volatile sig_atomic_t g_stop = 0;

static void on_sig(int sig)
{
    (void)sig;
    g_stop = 1;
}

static int send_desktop_control(mach_port_t srv, uint32_t action,
                                const char *label,
                                ca_msg_desktop_ctrl_rep_t *out_rep)
{
    mach_port_t reply = MACH_PORT_NULL;
    kern_return_t kr = mach_port_allocate(mach_task_self(),
                                          MACH_PORT_RIGHT_RECEIVE, &reply);
    if (kr != KERN_SUCCESS)
        return -1;

    ca_msg_desktop_ctrl_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND,
                                          MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = srv;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_DESKTOP_CONTROL;
    req.action = action;
    if (label != NULL) {
        strncpy(req.label, label, CA_TITLE_MAX - 1);
        req.label[CA_TITLE_MAX - 1] = '\0';
    }

    kr = mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                  sizeof(req), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS) {
        mach_port_destroy(mach_task_self(), reply);
        return -1;
    }

    union {
        ca_msg_desktop_ctrl_rep_t rep;
        unsigned char raw[256];
    } rbuf;
    memset(&rbuf, 0, sizeof(rbuf));
    kr = mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                  0, sizeof(rbuf), reply, 2000, MACH_PORT_NULL);
    mach_port_destroy(mach_task_self(), reply);
    if (kr != KERN_SUCCESS || rbuf.rep.header.msgh_id != CA_MSG_DESKTOP_CONTROL + 100)
        return -1;

    if (out_rep != NULL)
        *out_rep = rbuf.rep;
    return rbuf.rep.status;
}

static void write_ready_marker(const char *path, uint32_t dw, uint32_t dh,
                               uint32_t seq)
{
    FILE *f = fopen(path, "w");
    if (f == NULL)
        return;
    fprintf(f, "ready=1 pid=%d user=root disp=%ux%u seq=%u\n",
            (int)getpid(), dw, dh, seq);
    fclose(f);
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    setvbuf(stderr, NULL, _IONBF, 0);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGTERM, on_sig);
    signal(SIGINT, on_sig);

    mach_port_t self_svc = MACH_PORT_NULL;
    kern_return_t kr = bootstrap_check_in(bootstrap_port,
                                          "com.apple.loginwindow", &self_svc);
    fprintf(stderr, "LOGINWINDOW: checkin com.apple.loginwindow kr=%d port=%u\n",
            (int)kr, self_svc);

    mach_port_t carender = MACH_PORT_NULL;
    for (int i = 0; i < 60 && !g_stop; i++) {
        kr = bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &carender);
        if (kr == KERN_SUCCESS && carender != MACH_PORT_NULL)
            break;
        usleep(250000);
    }

    if (carender == MACH_PORT_NULL) {
        fprintf(stderr, "LOGINWINDOW: CARenderServer unavailable; staying idle\n");
        write_ready_marker("/tmp/loginwindow.ready", 0, 0, 0);
        while (!g_stop)
            sleep(30);
        return 0;
    }

    ca_msg_desktop_ctrl_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    int st = send_desktop_control(carender, CA_DESKTOP_ACT_SESSION_READY,
                                  "Desktop", &rep);
    fprintf(stderr, "LOGINWINDOW: desktop session ready st=%d user=root "
            "disp=%ux%u cursor=%d,%d seq=%u crc=0x%08x\n",
            st, rep.disp_width, rep.disp_height,
            rep.cursor_x, rep.cursor_y, rep.present_seq, rep.frame_crc);
    write_ready_marker("/tmp/loginwindow.ready", rep.disp_width, rep.disp_height,
                       rep.present_seq);
    write_ready_marker("/var/run/loginwindow.ready", rep.disp_width, rep.disp_height,
                       rep.present_seq);

    /* Non-blocking periodic clock refresh loop */
    while (!g_stop) {
        for (int s = 0; s < 30 && !g_stop; s++)
            sleep(1);
        if (g_stop)
            break;
        send_desktop_control(carender, CA_DESKTOP_ACT_TICK, NULL, NULL);
    }

    mach_port_deallocate(mach_task_self(), carender);
    return 0;
}
