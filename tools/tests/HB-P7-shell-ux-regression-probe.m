/* SPDX-License-Identifier: MPL-2.0
 * tools/tests/HB-P7-shell-ux-regression-probe.m -- P7-T19 Dual-Arch Dock &
 * SystemUIServer Shell UX Interaction Hardening Probe.
 *
 * Modes:
 *   --run-ipc-suite            Run full Mach IPC + multi-client SIGKILL + minimized-tile suite
 *   --query-ux                 Print one-line SUI_MSG_QUERY_UX snapshot for QMP HID checks
 *   --check-plist              Verify com.apple.dock.plist has zero duplicate entries
 *     [--expect-present PATH]  Require PATH to be in persistent-apps
 *     [--expect-absent  PATH]  Require PATH to NOT be in persistent-apps
 *   --set-dark <0|1>           Ensure SystemUIServer appearance mode is Light(0) or Dark(1)
 */
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurface.h>
#include "SkyLight/SkyLight.h"
#include "CARenderProto.h"
#include "StatusBarIPC.h"
#include "DockIPC.h"

static mach_port_t lookup_svc(const char *name)
{
    mach_port_t p = MACH_PORT_NULL;
    for (int i = 0; i < 40; i++) {
        if (bootstrap_look_up(bootstrap_port, (char *)name, &p) == KERN_SUCCESS &&
            p != MACH_PORT_NULL)
            return p;
        usleep(150000);
    }
    return MACH_PORT_NULL;
}

#define IPC_TIMEOUT_MS 15000

static int sui_query_ux(mach_port_t svc, sui_msg_query_ux_rep_t *out)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    sui_msg_query_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = svc;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = SUI_MSG_QUERY_UX;
    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                 sizeof(req), 0, MACH_PORT_NULL, IPC_TIMEOUT_MS, MACH_PORT_NULL) == KERN_SUCCESS) {
        union { sui_msg_query_ux_rep_t rep; unsigned char raw[2048]; } rbuf;
        memset(&rbuf, 0, sizeof(rbuf));
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                     0, sizeof(rbuf), reply, IPC_TIMEOUT_MS, MACH_PORT_NULL) == KERN_SUCCESS) {
            *out = rbuf.rep;
            rc = out->status;
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

static int sui_query_ex(mach_port_t svc, sui_msg_query_ex_rep_t *out)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    sui_msg_query_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = svc;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = SUI_MSG_QUERY_EX;
    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                 sizeof(req), 0, MACH_PORT_NULL, IPC_TIMEOUT_MS, MACH_PORT_NULL) == KERN_SUCCESS) {
        union { sui_msg_query_ex_rep_t rep; unsigned char raw[2048]; } rbuf;
        memset(&rbuf, 0, sizeof(rbuf));
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                     0, sizeof(rbuf), reply, IPC_TIMEOUT_MS, MACH_PORT_NULL) == KERN_SUCCESS) {
            *out = rbuf.rep;
            rc = out->status;
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

static int sui_action(mach_port_t svc, uint32_t act, uint32_t arg1, float fval, sui_msg_action_rep_t *out)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    sui_msg_action_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = svc;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = SUI_MSG_DISPATCH_ACTION;
    req.action = act;
    req.arg1 = arg1;
    req.fval = fval;
    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                 sizeof(req), 0, MACH_PORT_NULL, IPC_TIMEOUT_MS, MACH_PORT_NULL) == KERN_SUCCESS) {
        union { sui_msg_action_rep_t rep; unsigned char raw[256]; } rbuf;
        memset(&rbuf, 0, sizeof(rbuf));
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                     0, sizeof(rbuf), reply, IPC_TIMEOUT_MS, MACH_PORT_NULL) == KERN_SUCCESS) {
            if (out) *out = rbuf.rep;
            rc = rbuf.rep.status;
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

static IOSurfaceRef make_icon_surface(uint32_t bgra)
{
    int w = 16, h = 16, bpe = 4, bpr = w * bpe, pf = (int)0x42475241;
    CFMutableDictionaryRef props = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 5, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFNumberRef nW = CFNumberCreate(NULL, kCFNumberIntType, &w);
    CFNumberRef nH = CFNumberCreate(NULL, kCFNumberIntType, &h);
    CFNumberRef nBPE = CFNumberCreate(NULL, kCFNumberIntType, &bpe);
    CFNumberRef nBPR = CFNumberCreate(NULL, kCFNumberIntType, &bpr);
    CFNumberRef nPF = CFNumberCreate(NULL, kCFNumberIntType, &pf);
    CFDictionarySetValue(props, kIOSurfaceWidth, nW);
    CFDictionarySetValue(props, kIOSurfaceHeight, nH);
    CFDictionarySetValue(props, kIOSurfaceBytesPerElement, nBPE);
    CFDictionarySetValue(props, kIOSurfaceBytesPerRow, nBPR);
    CFDictionarySetValue(props, kIOSurfacePixelFormat, nPF);
    IOSurfaceRef s = IOSurfaceCreate(props);
    CFRelease(nW); CFRelease(nH); CFRelease(nBPE); CFRelease(nBPR); CFRelease(nPF);
    CFRelease(props);
    if (s && IOSurfaceLock(s, 0, NULL) == KERN_SUCCESS) {
        uint32_t *px = (uint32_t *)IOSurfaceGetBaseAddress(s);
        for (int i = 0; i < w * h; i++) px[i] = bgra;
        IOSurfaceUnlock(s, 0, NULL);
    }
    return s;
}

/* Child process hosting one NSStatusItem via StatusBarIPC.h, reporting
 * registration and received clicks back over a pipe. */
static void run_statusitem_child(const char *title, uint32_t bgra, int wr_fd)
{
    mach_port_t svc = lookup_svc(EDEN_SUI_SERVICE_NAME);
    if (svc == MACH_PORT_NULL) _exit(10);

    mach_port_t cb = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &cb) != KERN_SUCCESS)
        _exit(11);
    mach_port_insert_right(mach_task_self(), cb, cb, MACH_MSG_TYPE_MAKE_SEND);

    IOSurfaceRef icon = make_icon_surface(bgra);
    mach_port_t sport = icon ? IOSurfaceCreateMachPort(icon) : MACH_PORT_NULL;

    mach_port_t reply = MACH_PORT_NULL;
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply);

    sui_msg_add_port_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS_COMPLEX |
        MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = svc;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = SUI_MSG_ADD_ITEM_PORT;
    req.body.msgh_descriptor_count = 2;
    req.callback_port.name = cb;
    req.callback_port.disposition = MACH_MSG_TYPE_COPY_SEND;
    req.callback_port.type = MACH_MSG_PORT_DESCRIPTOR;
    req.icon_surface_port.name = sport;
    req.icon_surface_port.disposition = MACH_MSG_TYPE_COPY_SEND;
    req.icon_surface_port.type = MACH_MSG_PORT_DESCRIPTOR;
    req.pid = (int32_t)getpid();
    req.length = 0.0f;
    req.visible = 1;
    strncpy(req.title, title, SUI_TITLE_MAX - 1);

    uint32_t my_id = 0;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                 sizeof(req), 0, MACH_PORT_NULL, IPC_TIMEOUT_MS, MACH_PORT_NULL) == KERN_SUCCESS) {
        union { sui_msg_add_rep_t rep; unsigned char raw[256]; } rbuf;
        memset(&rbuf, 0, sizeof(rbuf));
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                     0, sizeof(rbuf), reply, IPC_TIMEOUT_MS, MACH_PORT_NULL) == KERN_SUCCESS &&
            rbuf.rep.status == 0) {
            my_id = rbuf.rep.item_id;
        }
    }
    if (sport != MACH_PORT_NULL)
        mach_port_deallocate(mach_task_self(), sport);
    mach_port_destroy(mach_task_self(), reply);

    char msg[64];
    int len = snprintf(msg, sizeof(msg), "REG %u\n", my_id);
    (void)write(wr_fd, msg, (size_t)len);
    if (my_id == 0) _exit(12);

    /* Wait for clicks until killed */
    while (1) {
        union { sui_msg_clicked_t clk; unsigned char raw[256]; } cbuf;
        memset(&cbuf, 0, sizeof(cbuf));
        kern_return_t kr = mach_msg(&cbuf.clk.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                                    0, sizeof(cbuf), cb, 500, MACH_PORT_NULL);
        if (kr == KERN_SUCCESS && cbuf.clk.header.msgh_id == SUI_MSG_ITEM_CLICKED) {
            len = snprintf(msg, sizeof(msg), "CLK %u\n", cbuf.clk.item_id);
            (void)write(wr_fd, msg, (size_t)len);
        }
    }
}

static int read_pipe_line(int fd, char *buf, size_t sz, int timeout_ms)
{
    size_t pos = 0;
    int waited = 0;
    while (waited < timeout_ms && pos + 1 < sz) {
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(fd, &rfds);
        struct timeval tv = { 0, 50000 };
        int r = select(fd + 1, &rfds, NULL, NULL, &tv);
        if (r > 0) {
            char ch = 0;
            ssize_t n = read(fd, &ch, 1);
            if (n <= 0) break;
            if (ch == '\n') { buf[pos] = '\0'; return 0; }
            buf[pos++] = ch;
        } else {
            waited += 50;
        }
    }
    buf[pos] = '\0';
    return -1;
}

static int dock_query(mach_port_t dock_svc, dock_msg_query_rep_t *out)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    dock_msg_query_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = dock_svc;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = DOCK_MSG_QUERY;
    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                 sizeof(req), 0, MACH_PORT_NULL, IPC_TIMEOUT_MS, MACH_PORT_NULL) == KERN_SUCCESS) {
        union { dock_msg_query_rep_t rep; unsigned char raw[2048]; } rbuf;
        memset(&rbuf, 0, sizeof(rbuf));
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                     0, sizeof(rbuf), reply, IPC_TIMEOUT_MS, MACH_PORT_NULL) == KERN_SUCCESS) {
            *out = rbuf.rep;
            rc = 0;
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

static void sls_set_win_title(mach_port_t carender, uint32_t wid, const char *title)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return;
    ca_msg_win_set_title_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_SET_TITLE;
    req.wid = wid;
    req.titled = 1;
    strncpy(req.title, title, sizeof(req.title) - 1);
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                 sizeof(req), 0, MACH_PORT_NULL, IPC_TIMEOUT_MS, MACH_PORT_NULL) == KERN_SUCCESS) {
        union { ca_msg_win_rep_t rep; unsigned char raw[128]; } rbuf;
        (void)mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                       0, sizeof(rbuf), reply, IPC_TIMEOUT_MS, MACH_PORT_NULL);
    }
    mach_port_destroy(mach_task_self(), reply);
}

static void sls_set_win_minimized(mach_port_t carender, uint32_t wid, uint32_t minimized)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return;
    ca_msg_wm_action_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_WM_ACTION;
    req.wid = wid;
    req.action = minimized ? CA_WM_ACT_MINIMIZE : CA_WM_ACT_DEMINIATURIZE;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                 sizeof(req), 0, MACH_PORT_NULL, IPC_TIMEOUT_MS, MACH_PORT_NULL) == KERN_SUCCESS) {
        union { ca_msg_win_rep_t rep; unsigned char raw[128]; } rbuf;
        (void)mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                       0, sizeof(rbuf), reply, IPC_TIMEOUT_MS, MACH_PORT_NULL);
    }
    mach_port_destroy(mach_task_self(), reply);
}

static int run_ipc_suite(void)
{
    int fails = 0;
    mach_port_t sui = lookup_svc(EDEN_SUI_SERVICE_NAME);
    mach_port_t dock = lookup_svc(EDEN_DOCK_SERVICE_NAME);
    mach_port_t carender = lookup_svc(CA_RENDER_SERVICE_NAME);
    if (sui == MACH_PORT_NULL || dock == MACH_PORT_NULL || carender == MACH_PORT_NULL) {
        printf("PROBE_FAIL: services unavailable sui=%u dock=%u sls=%u\n", sui, dock, carender);
        return 1;
    }

    /* 1. Zero-Flicker Menu Bar Hover-Scrub & Submenu Lifecycle */
    {
        sui_msg_query_ux_rep_t ux;
        int ok = 1;
        sui_action(sui, SUI_ACT_DISMISS_ALL, 0, 0.0f, NULL);
        if (sui_query_ux(sui, &ux) != 0 || ux.menubar_title_count < 4) ok = 0;
        uint32_t sw0 = ux.menu_switch_count;
        uint32_t flk0 = ux.menu_flicker_order_outs;

        if (ok && sui_action(sui, SUI_ACT_OPEN_MENU, 0, 0.0f, NULL) != 0) ok = 0;
        if (ok && (sui_query_ux(sui, &ux) != 0 || ux.active_menu_idx != 0 || ux.open_surface_count != 1)) ok = 0;

        for (uint32_t m = 1; m <= 4 && ok; m++) {
            if (sui_action(sui, SUI_ACT_SCRUB_MENU, m, 0.0f, NULL) != 0) { ok = 0; break; }
            if (sui_query_ux(sui, &ux) != 0 || ux.active_menu_idx != (int32_t)m || ux.open_surface_count != 1)
                ok = 0;
        }
        if (ok && (ux.menu_switch_count < sw0 + 4 || ux.menu_flicker_order_outs != flk0)) ok = 0;

        /* Open submenu on Apple (row 3 = Recent Items) */
        if (ok && sui_action(sui, SUI_ACT_SCRUB_MENU, 0, 0.0f, NULL) != 0) ok = 0;
        if (ok && sui_action(sui, SUI_ACT_OPEN_SUBMENU, 3, 0.0f, NULL) != 0) ok = 0;
        if (ok && (sui_query_ux(sui, &ux) != 0 || ux.active_submenu_row != 3 || ux.submenu_popup_w <= 0)) ok = 0;

        /* Dismiss all cleanly */
        if (ok && sui_action(sui, SUI_ACT_DISMISS_ALL, 0, 0.0f, NULL) != 0) ok = 0;
        if (ok && (sui_query_ux(sui, &ux) != 0 || ux.active_menu_idx != -1 ||
                   ux.active_submenu_row != -1 || ux.open_surface_count != 0)) ok = 0;

        if (ok) printf("CHECK_PASS SUI_MENUBAR_SCRUB_SUBMENU titles=%u switches=%u flicker=%u\n",
                       ux.menubar_title_count, ux.menu_switch_count - sw0, ux.menu_flicker_order_outs);
        else { printf("CHECK_FAIL SUI_MENUBAR_SCRUB_SUBMENU\n"); fails++; }
    }

    /* 2. Popover & Menu Mutual Exclusion (strictly <= 1 open surface) */
    {
        sui_msg_query_ux_rep_t ux;
        int ok = 1;
        sui_action(sui, SUI_ACT_OPEN_MENU, 0, 0.0f, NULL);
        uint32_t pops[4] = { SUI_POPOVER_SOUND, SUI_POPOVER_NETWORK, SUI_POPOVER_APPEARANCE, SUI_POPOVER_CLOCK };
        for (int i = 0; i < 4 && ok; i++) {
            if (sui_action(sui, SUI_ACT_OPEN_POPOVER, pops[i], 0.0f, NULL) != 0) { ok = 0; break; }
            if (sui_query_ux(sui, &ux) != 0 || ux.active_popover != pops[i] ||
                ux.active_menu_idx != -1 || ux.open_surface_count != 1)
                ok = 0;
        }
        /* Opening a menu while Clock popover is open must close popover atomically */
        if (ok && sui_action(sui, SUI_ACT_OPEN_MENU, 2, 0.0f, NULL) != 0) ok = 0;
        if (ok && (sui_query_ux(sui, &ux) != 0 || ux.active_popover != SUI_POPOVER_NONE ||
                   ux.active_menu_idx != 2 || ux.open_surface_count != 1)) ok = 0;
        sui_action(sui, SUI_ACT_DISMISS_ALL, 0, 0.0f, NULL);
        if (ok && (sui_query_ux(sui, &ux) != 0 || ux.open_surface_count != 0)) ok = 0;

        if (ok) printf("CHECK_PASS SUI_POPOVER_MUTUAL_EXCLUSION\n");
        else { printf("CHECK_FAIL SUI_POPOVER_MUTUAL_EXCLUSION\n"); fails++; }
    }

    /* 3 & 4. Multi-Icon NSStatusItem Packing, Click Hit-Testing & SIGKILL Slot Reclamation */
    {
        int pfd[3][2];
        pid_t cpids[3] = { -1, -1, -1 };
        uint32_t cids[3] = { 0, 0, 0 };
        const char *titles[3] = { "S1", "S2", "S3" };
        uint32_t colors[3] = { 0xFF2A84F4u, 0xFF2EC27Eu, 0xFFE5A50Au };
        int pack_ok = 1;

        for (int i = 0; i < 3; i++) {
            if (pipe(pfd[i]) != 0) { pack_ok = 0; break; }
            pid_t pid = fork();
            if (pid == 0) {
                close(pfd[i][0]);
                run_statusitem_child(titles[i], colors[i], pfd[i][1]);
                _exit(0);
            }
            close(pfd[i][1]);
            cpids[i] = pid;
            char line[64];
            if (read_pipe_line(pfd[i][0], line, sizeof(line), 20000) == 0 &&
                sscanf(line, "REG %u", &cids[i]) == 1 && cids[i] != 0) {
                /* registered */
            } else {
                pack_ok = 0;
            }
            usleep(60000);
        }

        sui_msg_query_ex_rep_t q1;
        int32_t old_s3_x = 0;
        uint32_t reap0 = 0;
        if (pack_ok && sui_query_ex(sui, &q1) == 0 && q1.item_count >= 3) {
            reap0 = q1.dead_reap_count;
            /* Verify deterministic right-to-left non-overlapping packing for our 3 items */
            int idx[3] = { -1, -1, -1 };
            for (uint32_t k = 0; k < q1.item_count; k++) {
                for (int c = 0; c < 3; c++)
                    if (q1.item_ids[k] == cids[c]) idx[c] = (int)k;
            }
            if (idx[0] < 0 || idx[1] < 0 || idx[2] < 0) pack_ok = 0;
            else {
                /* Strictly right-to-left: item_x[c+1] + item_w[c+1] < item_x[c] */
                if (!(q1.item_x[idx[1]] + q1.item_w[idx[1]] < q1.item_x[idx[0]] &&
                      q1.item_x[idx[2]] + q1.item_w[idx[2]] < q1.item_x[idx[1]]))
                    pack_ok = 0;
                old_s3_x = q1.item_x[idx[2]];
            }
            /* Click each of the 3 items and confirm exact child receives its own item_id */
            for (int c = 0; c < 3 && pack_ok; c++) {
                if (sui_action(sui, SUI_ACT_CLICK_ITEM, cids[c], 0.0f, NULL) != 0) {
                    pack_ok = 0;
                    break;
                }
                char line[64];
                uint32_t got_id = 0;
                if (read_pipe_line(pfd[c][0], line, sizeof(line), 15000) != 0 ||
                    sscanf(line, "CLK %u", &got_id) != 1 || got_id != cids[c])
                    pack_ok = 0;
            }
        } else {
            pack_ok = 0;
        }

        if (pack_ok) printf("CHECK_PASS SUI_MULTI_STATUSITEM_PACK_AND_CLICK ids=%u,%u,%u\n",
                            cids[0], cids[1], cids[2]);
        else { printf("CHECK_FAIL SUI_MULTI_STATUSITEM_PACK_AND_CLICK\n"); fails++; }

        /* SIGKILL middle client ("S2") -> verify immediate reap & repack */
        int reap_ok = pack_ok;
        if (cpids[1] > 0) {
            kill(cpids[1], SIGKILL);
            waitpid(cpids[1], NULL, 0);
            cpids[1] = -1;
        }
        sui_msg_query_ex_rep_t q2;
        memset(&q2, 0, sizeof(q2));
        int reaped = 0;
        for (int tries = 0; tries < 60 && reap_ok; tries++) {
            usleep(200000);
            if (sui_query_ex(sui, &q2) == 0 && q2.dead_reap_count > reap0) {
                int has_s2 = 0, idx_s3 = -1;
                for (uint32_t k = 0; k < q2.item_count; k++) {
                    if (q2.item_ids[k] == cids[1]) has_s2 = 1;
                    if (q2.item_ids[k] == cids[2]) idx_s3 = (int)k;
                }
                if (!has_s2 && idx_s3 >= 0 && q2.item_x[idx_s3] > old_s3_x) {
                    reaped = 1;
                    break;
                }
            }
        }
        if (!reaped) reap_ok = 0;
        /* Verify clicking repacked S3 still delivers to child 3 */
        if (reap_ok) {
            if (sui_action(sui, SUI_ACT_CLICK_ITEM, cids[2], 0.0f, NULL) != 0) reap_ok = 0;
            char line[64];
            uint32_t got_id = 0;
            if (read_pipe_line(pfd[2][0], line, sizeof(line), 15000) != 0 ||
                sscanf(line, "CLK %u", &got_id) != 1 || got_id != cids[2])
                reap_ok = 0;
        }

        /* Clean up remaining children */
        for (int i = 0; i < 3; i++) {
            if (cpids[i] > 0) {
                kill(cpids[i], SIGKILL);
                waitpid(cpids[i], NULL, 0);
            }
            close(pfd[i][0]);
        }
        usleep(250000);

        if (reap_ok) printf("CHECK_PASS SUI_SIGKILL_REAP_AND_REPACK reaps=%u\n", q2.dead_reap_count - reap0);
        else { printf("CHECK_FAIL SUI_SIGKILL_REAP_AND_REPACK\n"); fails++; }
    }

    /* 5. Dock Minimized-Tile Restore & Zombie Thumbnail Cleanup */
    {
        int ok = 1;
        int fail_step = 0;
        uint32_t last_min = 0;
        CGSConnectionID cid = SLSMainConnectionID();
        CGRect r = CGRectMake(0, 0, 260, 160);
        CGSRegionRef rgn = NULL;
        CGSWindowID wid = 0;
        IOSurfaceRef wsurf = NULL;
        if (cid == 0 || SLSNewRegionWithRect(&r, &rgn) != kSLSErrorSuccess || !rgn ||
            SLSNewWindow(cid, 2, 180.0f, 180.0f, rgn, &wid) != kSLSErrorSuccess || wid == 0) {
            ok = 0; fail_step = 1;
        }
        if (rgn) SLSReleaseRegion(rgn);
        if (ok) {
            /* Attach a small backing surface so SkyLightServer includes wid in CA_MSG_WIN_LIST */
            wsurf = make_icon_surface(0xFF3A7BD5u);
            if (wsurf) {
                mach_port_t sport = IOSurfaceCreateMachPort(wsurf);
                if (sport != MACH_PORT_NULL) {
                    mach_port_t reply = MACH_PORT_NULL;
                    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) == KERN_SUCCESS) {
                        ca_msg_win_set_surface_req_t sreq;
                        memset(&sreq, 0, sizeof(sreq));
                        sreq.header.msgh_bits = MACH_MSGH_BITS_COMPLEX |
                            MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
                        sreq.header.msgh_size = sizeof(sreq);
                        sreq.header.msgh_remote_port = carender;
                        sreq.header.msgh_local_port = reply;
                        sreq.header.msgh_id = CA_MSG_WIN_SET_SURFACE;
                        sreq.body.msgh_descriptor_count = 1;
                        sreq.surface_port.name = sport;
                        sreq.surface_port.disposition = MACH_MSG_TYPE_COPY_SEND;
                        sreq.surface_port.type = MACH_MSG_PORT_DESCRIPTOR;
                        sreq.wid = wid;
                        if (mach_msg(&sreq.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                     sizeof(sreq), 0, MACH_PORT_NULL, IPC_TIMEOUT_MS, MACH_PORT_NULL) == KERN_SUCCESS) {
                            union { ca_msg_win_rep_t rep; unsigned char raw[128]; } rbuf;
                            (void)mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                                           0, sizeof(rbuf), reply, IPC_TIMEOUT_MS, MACH_PORT_NULL);
                        }
                        mach_port_destroy(mach_task_self(), reply);
                    }
                    mach_port_deallocate(mach_task_self(), sport);
                }
            }
            sls_set_win_title(carender, wid, "UXProbeWin");
            SLSOrderWindow(cid, wid, kCGSOrderAbove, 0);
            usleep(250000);

            /* Minimize -> Dock must show minimized tile (poll for TCG latency) */
            sls_set_win_minimized(carender, wid, 1);
            dock_msg_query_rep_t dq;
            memset(&dq, 0, sizeof(dq));
            int got = 0;
            for (int t = 0; t < 48; t++) {
                usleep(250000);
                memset(&dq, 0, sizeof(dq));
                if (dock_query(dock, &dq) == 0 && dq.minimized_count >= 1) { got = 1; break; }
            }
            if (!got) { ok = 0; fail_step = 2; last_min = dq.minimized_count; }

            /* Restore -> Dock must immediately clear minimized tile */
            if (ok) {
                sls_set_win_minimized(carender, wid, 0);
                got = 0;
                for (int t = 0; t < 48; t++) {
                    usleep(250000);
                    memset(&dq, 0, sizeof(dq));
                    if (dock_query(dock, &dq) == 0 && dq.minimized_count == 0) { got = 1; break; }
                }
                if (!got) { ok = 0; fail_step = 3; last_min = dq.minimized_count; }
            }

            /* Minimize again, then destroy window -> zero zombie thumbnail */
            if (ok) {
                sls_set_win_minimized(carender, wid, 1);
                got = 0;
                for (int t = 0; t < 48; t++) {
                    usleep(250000);
                    memset(&dq, 0, sizeof(dq));
                    if (dock_query(dock, &dq) == 0 && dq.minimized_count >= 1) { got = 1; break; }
                }
                if (!got) { ok = 0; fail_step = 4; last_min = dq.minimized_count; }
            }
            SLSReleaseWindow(cid, wid);
            if (wsurf) CFRelease(wsurf);
            if (ok) {
                got = 0;
                for (int t = 0; t < 48; t++) {
                    usleep(250000);
                    memset(&dq, 0, sizeof(dq));
                    if (dock_query(dock, &dq) == 0 && dq.minimized_count == 0) {
                        int zombie = 0;
                        for (uint32_t i = 0; i < dq.tile_count; i++) {
                            if (strcmp(dq.tile_names[i], "UXProbeWin") == 0) zombie = 1;
                        }
                        if (!zombie) { got = 1; break; }
                    }
                }
                if (!got) {
                    ok = 0; fail_step = (dq.minimized_count != 0) ? 5 : 6; last_min = dq.minimized_count;
                }
            }
        }
        if (ok) printf("CHECK_PASS DOCK_MINIMIZED_TILE_RESTORE_AND_ZOMBIE_CLEANUP\n");
        else { printf("CHECK_FAIL DOCK_MINIMIZED_TILE_RESTORE_AND_ZOMBIE_CLEANUP step=%d min=%u\n", fail_step, last_min); fails++; }
    }

    printf("IPC_SUITE_DONE FAILS=%d\n", fails);
    return fails ? 1 : 0;
}

static int check_plist_mode(const char *expect_present, const char *expect_absent)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    const char *home = getenv("HOME");
    if (!home || !home[0]) home = "/var/root";
    NSString *ppath = [NSString stringWithFormat:@"%s/Library/Preferences/com.apple.dock.plist", home];
    NSDictionary *plist = [NSDictionary dictionaryWithContentsOfFile:ppath];
    NSArray *pers = [plist objectForKey:@"persistent-apps"];
    if (!pers || ![pers isKindOfClass:[NSArray class]]) {
        printf("PLIST_FAIL missing persistent-apps at %s\n", [ppath UTF8String]);
        [pool release];
        return 1;
    }

    NSMutableSet *seen = [NSMutableSet set];
    int dups = 0;
    int found_present = 0;
    int found_absent = 0;
    for (id item in pers) {
        NSString *u = nil;
        if ([item isKindOfClass:[NSDictionary class]]) {
            NSDictionary *td = [item objectForKey:@"tile-data"];
            NSDictionary *fd = [td objectForKey:@"file-data"];
            u = [fd objectForKey:@"_CFURLString"];
        }
        if (!u) continue;
        NSString *p = [u hasPrefix:@"file://"] ? [u substringFromIndex:7] : u;
        while ([p length] > 1 && [p hasSuffix:@"/"])
            p = [p substringToIndex:[p length] - 1];
        if ([seen containsObject:p]) dups++;
        [seen addObject:p];
        if (expect_present && strcmp([p UTF8String], expect_present) == 0) found_present = 1;
        if (expect_absent && strcmp([p UTF8String], expect_absent) == 0) found_absent = 1;
    }

    int ok = (dups == 0);
    if (expect_present && !found_present) ok = 0;
    if (expect_absent && found_absent) ok = 0;
    printf("PLIST_%s count=%lu dups=%d present=%d absent_hit=%d\n",
           ok ? "OK" : "FAIL", (unsigned long)[seen count], dups, found_present, found_absent);
    [pool release];
    return ok ? 0 : 1;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 2) {
        fprintf(stderr, "Usage: %s --run-ipc-suite | --query-ux | --check-plist | --set-dark <0|1>\n", argv[0]);
        return 2;
    }

    if (strcmp(argv[1], "--run-ipc-suite") == 0) {
        return run_ipc_suite();
    } else if (strcmp(argv[1], "--query-ux") == 0) {
        mach_port_t sui = lookup_svc(EDEN_SUI_SERVICE_NAME);
        sui_msg_query_ux_rep_t ux;
        if (sui == MACH_PORT_NULL || sui_query_ux(sui, &ux) != 0) {
            printf("UX_ERR\n");
            return 1;
        }
        printf("UX menu=%d sub=%d pop=%u open=%u sw=%u flk=%u dis=%u titles=%u active='%s'\n",
               ux.active_menu_idx, ux.active_submenu_row, ux.active_popover,
               ux.open_surface_count, ux.menu_switch_count, ux.menu_flicker_order_outs,
               ux.dismiss_count, ux.menubar_title_count, ux.active_menu_title);
        return 0;
    } else if (strcmp(argv[1], "--check-plist") == 0) {
        const char *pres = NULL, *abs = NULL;
        for (int i = 2; i + 1 < argc; i += 2) {
            if (strcmp(argv[i], "--expect-present") == 0) pres = argv[i + 1];
            else if (strcmp(argv[i], "--expect-absent") == 0) abs = argv[i + 1];
        }
        return check_plist_mode(pres, abs);
    } else if (strcmp(argv[1], "--set-dark") == 0 && argc >= 3) {
        int want = atoi(argv[2]) ? 1 : 0;
        mach_port_t sui = lookup_svc(EDEN_SUI_SERVICE_NAME);
        sui_msg_query_ex_rep_t q;
        if (sui == MACH_PORT_NULL || sui_query_ex(sui, &q) != 0) return 1;
        if (q.dark_mode != want)
            sui_action(sui, SUI_ACT_TOGGLE_APPEARANCE, 0, 0.0f, NULL);
        usleep(200000);
        if (sui_query_ex(sui, &q) != 0 || q.dark_mode != want) return 1;
        printf("DARK_SET dark=%d\n", q.dark_mode);
        return 0;
    }
    return 2;
}
