/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * dock_window.c -- Is the Dock running with a window on screen?
 *
 * On EdenOS (installed as /usr/local/bin/eden_dock_window) it needs all of:
 *   - a process named Dock;
 *   - a reply from the Dock's own service, sent by that process, with at least
 *     one tile and a shelf rectangle;
 *   - a window in the window server that is on screen, spans the display width,
 *     reaches its bottom edge and holds that rectangle.
 * The window server cannot name the owner of a window at the Dock's level, so
 * the window is matched by these properties, not by process id. It also does
 * not show that anything was drawn in the window.
 *
 *   eden_dock_window                  exit 0 if all of the above holds
 *   eden_dock_window --test-offscreen take the window off screen, require the
 *                                     check to fail, put it back
 *
 * With -DDOCK_WINDOW_HOST it builds on macOS and applies the same window rule
 * to the real Dock through CGWindowListCopyWindowInfo, matched by owner pid.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/sysctl.h>
#include <unistd.h>

#ifdef DOCK_WINDOW_HOST
#include <CoreGraphics/CoreGraphics.h>
#else
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include "CARenderProto.h"
#include "DockIPC.h"
#endif

#define IPC_TIMEOUT_MS 2000
#define RECEIVE_MAX 8192
#define MAX_PROCS 1024

typedef struct {
    double x, y, w, h;
} rect_t;

/* The window rule, shared by both builds. shelf may be NULL. */
static int covers_dock_area(int onscreen, rect_t win, rect_t display, const rect_t *shelf) {
    if (!onscreen || win.w <= 0 || win.h <= 0)
        return 0;
    if (win.x > display.x || win.x + win.w < display.x + display.w ||
        win.y + win.h < display.y + display.h)
        return 0;
    if (shelf == NULL)
        return 1;
    return shelf->w > 0 && shelf->h > 0 && shelf->x >= win.x && shelf->y >= win.y &&
           shelf->x + shelf->w <= win.x + win.w && shelf->y + shelf->h <= win.y + win.h;
}

static pid_t find_dock_pid(void) {
    static struct kinfo_proc procs[MAX_PROCS];
    int mib[3] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL};
    size_t len = sizeof(procs);
    if (sysctl(mib, 3, procs, &len, NULL, 0) != 0)
        return 0;
    for (size_t i = 0; i < len / sizeof(procs[0]); i++) {
        if (strcmp(procs[i].kp_proc.p_comm, "Dock") == 0 && procs[i].kp_proc.p_stat != SZOMB)
            return procs[i].kp_proc.p_pid;
    }
    return 0;
}

#ifdef DOCK_WINDOW_HOST

static double number(CFDictionaryRef d, CFStringRef key) {
    double v = 0;
    CFNumberRef n = CFDictionaryGetValue(d, key);
    if (n != NULL)
        CFNumberGetValue(n, kCFNumberDoubleType, &v);
    return v;
}

int main(void) {
    pid_t dock = find_dock_pid();
    CGRect main_display = CGDisplayBounds(CGMainDisplayID());
    rect_t display = {main_display.origin.x, main_display.origin.y, main_display.size.width,
                      main_display.size.height};
    CFArrayRef list = CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly, kCGNullWindowID);
    if (dock == 0 || list == NULL) {
        printf("DOCK-WINDOW FAIL: no Dock process or no window list\n");
        return 1;
    }
    int matches = 0;
    for (CFIndex i = 0; i < CFArrayGetCount(list); i++) {
        CFDictionaryRef d = CFArrayGetValueAtIndex(list, i);
        CGRect b = CGRectZero;
        CFDictionaryRef bounds = CFDictionaryGetValue(d, kCGWindowBounds);
        /* Dock also owns the desktop picture; only its own level counts. */
        if ((pid_t)number(d, kCGWindowOwnerPID) != dock ||
            (int)number(d, kCGWindowLayer) != CGWindowLevelForKey(kCGDockWindowLevelKey) ||
            bounds == NULL || !CGRectMakeWithDictionaryRepresentation(bounds, &b))
            continue;
        rect_t win = {b.origin.x, b.origin.y, b.size.width, b.size.height};
        int ok = covers_dock_area(1, win, display, NULL);
        matches += ok;
        printf("window layer=%d bounds=%.0f,%.0f,%.0f,%.0f match=%d\n",
               (int)number(d, kCGWindowLayer), win.x, win.y, win.w, win.h, ok);
    }
    CFRelease(list);
    printf("DOCK-WINDOW %s: pid=%d display=%.0fx%.0f matching=%d\n", matches ? "OK" : "FAIL",
           (int)dock, display.w, display.h, matches);
    return matches ? 0 : 1;
}

#else /* EdenOS guest */

#define FIRST_WID 0x100u
#define WID_GAP 4096u
#define MAX_MATCH 8

_Static_assert(sizeof(ca_msg_wm_query_rep_t) <= RECEIVE_MAX, "window query reply too large");
_Static_assert(sizeof(ca_msg_win_list_rep_t) <= RECEIVE_MAX, "window list reply too large");
_Static_assert(sizeof(dock_msg_query_rep_t) <= RECEIVE_MAX, "Dock reply too large");

static mach_port_t lookup(const char *name) {
    mach_port_t port = MACH_PORT_NULL;
    if (bootstrap_look_up(bootstrap_port, (char *)name, &port) != KERN_SUCCESS)
        return MACH_PORT_NULL;
    return port;
}

/* Send req and receive msgh_id + 100 into rep. sender receives the replying pid. */
static int rpc(mach_port_t port, mach_msg_header_t *req, mach_msg_size_t req_size, int id,
               void *rep, mach_msg_size_t rep_size, pid_t *sender) {
    union {
        mach_msg_header_t header;
        unsigned char raw[RECEIVE_MAX + sizeof(mach_msg_max_trailer_t)];
    } buf;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    req->msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req->msgh_size = req_size;
    req->msgh_remote_port = port;
    req->msgh_local_port = reply;
    req->msgh_id = id;
    int rc = -1;
    memset(&buf, 0, sizeof(buf));
    if (mach_msg(req, MACH_SEND_MSG | MACH_SEND_TIMEOUT, req_size, 0, MACH_PORT_NULL,
                 IPC_TIMEOUT_MS, MACH_PORT_NULL) == KERN_SUCCESS &&
        mach_msg(&buf.header,
                 MACH_RCV_MSG | MACH_RCV_TIMEOUT |
                     MACH_RCV_TRAILER_TYPE(MACH_MSG_TRAILER_FORMAT_0) |
                     MACH_RCV_TRAILER_ELEMENTS(MACH_RCV_TRAILER_AUDIT),
                 0, sizeof(buf), reply, IPC_TIMEOUT_MS, MACH_PORT_NULL) == KERN_SUCCESS &&
        buf.header.msgh_id == id + 100 && buf.header.msgh_size >= rep_size) {
        mach_msg_audit_trailer_t trailer;
        memcpy(&trailer, buf.raw + ((buf.header.msgh_size + 3u) & ~3u), sizeof(trailer));
        if (sender != NULL)
            *sender = (pid_t)trailer.msgh_audit.val[5];
        memcpy(rep, buf.raw, rep_size);
        rc = 0;
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

static int wm_query(mach_port_t server, uint32_t wid, ca_msg_wm_query_rep_t *rep) {
    ca_msg_wm_query_req_t req;
    memset(&req, 0, sizeof(req));
    req.wid = wid;
    return rpc(server, &req.header, sizeof(req), CA_MSG_WM_QUERY, rep, sizeof(*rep), NULL);
}

static int wm_action(mach_port_t server, uint32_t wid, uint32_t action) {
    ca_msg_wm_action_req_t req;
    ca_msg_win_rep_t rep;
    memset(&req, 0, sizeof(req));
    req.wid = wid;
    req.action = action;
    if (rpc(server, &req.header, sizeof(req), CA_MSG_WIN_WM_ACTION, &rep, sizeof(rep), NULL) != 0)
        return -1;
    return rep.status;
}

/* The Dock's own answer: tiles and shelf rectangle in pixels. */
static const char *query_dock(pid_t dock, rect_t *shelf, uint32_t *tiles) {
    mach_port_t port = lookup(EDEN_DOCK_SERVICE_NAME);
    dock_msg_query_req_t req;
    static dock_msg_query_rep_t rep;
    pid_t sender = 0;
    if (port == MACH_PORT_NULL)
        return "no Dock service";
    memset(&req, 0, sizeof(req));
    if (rpc(port, &req.header, sizeof(req), DOCK_MSG_QUERY, &rep, sizeof(rep), &sender) != 0)
        return "no reply from the Dock service";
    if (sender != dock)
        return "the Dock service reply is not from the Dock process";
    if (rep.status != 0 || rep.tile_count == 0 || rep.dock_w <= 0 || rep.dock_h <= 0)
        return "the Dock reports no tiles or no shelf";
    *shelf = (rect_t){rep.dock_x, rep.dock_y, rep.dock_w, rep.dock_h};
    *tiles = rep.tile_count;
    return NULL;
}

/*
 * Collect the windows that satisfy the window rule. Windows in the server's
 * normal list (below level 20) are not the Dock. Returns the count, or -1.
 */
static int find_windows(mach_port_t server, const rect_t *shelf, uint32_t *out, rect_t *out_rect,
                        int verbose) {
    static ca_msg_win_list_rep_t normal;
    ca_msg_win_list_req_t list_req;
    ca_msg_wm_query_rep_t rep;
    memset(&list_req, 0, sizeof(list_req));
    if (rpc(server, &list_req.header, sizeof(list_req), CA_MSG_WIN_LIST, &normal, sizeof(normal),
            NULL) != 0 ||
        wm_query(server, 0, &rep) != 0)
        return -1;
    rect_t display = {0, 0, rep.disp_width, rep.disp_height};
    if (display.w <= 0 || display.h <= 0)
        return -1;
    uint32_t total = rep.active_windows, seen = 0;
    int matches = 0;
    /* Window numbers are handed out in order; a long gap means there are no more. */
    for (uint32_t wid = FIRST_WID, gap = 0; gap < WID_GAP && seen < total; wid++, gap++) {
        if (wm_query(server, wid, &rep) != 0)
            return -1;
        if (rep.status != 0)
            continue;
        seen++;
        gap = 0;
        int listed = 0;
        for (uint32_t i = 0; i < normal.count && i < CA_WIN_LIST_MAX; i++)
            listed |= normal.wins[i].wid == wid;
        rect_t win = {rep.x, rep.y, rep.w, rep.h};
        int ok = !listed && !rep.titled && !rep.minimized && !rep.closed_by_wm &&
                 covers_dock_area((int)rep.onscreen, win, display, shelf);
        if (verbose)
            printf("window wid=%#x bounds=%.0f,%.0f,%.0f,%.0f onscreen=%u normal=%d match=%d\n",
                   wid, win.x, win.y, win.w, win.h, rep.onscreen, listed, ok);
        if (ok && matches < MAX_MATCH) {
            out[matches] = wid;
            out_rect[matches] = win;
            matches++;
        }
    }
    return matches;
}

static int check(mach_port_t server, uint32_t *wids, int *count) {
    uint32_t tiles = 0;
    rect_t shelf = {0, 0, 0, 0}, rects[MAX_MATCH];
    pid_t dock = find_dock_pid();
    const char *why = dock == 0 ? "no Dock process" : query_dock(dock, &shelf, &tiles);
    /* Without the Dock's answer, still report the windows that could be its. */
    int n = find_windows(server, why == NULL ? &shelf : NULL, wids, rects, 0);
    if (why == NULL && n < 0)
        why = "the window server did not answer";
    if (why == NULL && n == 0)
        why = "no window on screen over the Dock area";
    if (count != NULL)
        *count = n;
    if (why != NULL) {
        printf("DOCK-WINDOW FAIL: %s; fullscreen_windows=%d\n", why, n);
        return 1;
    }
    printf("DOCK-WINDOW OK: pid=%d tiles=%u shelf=%.0f,%.0f,%.0f,%.0f windows=%d wid=%#x "
           "bounds=%.0f,%.0f,%.0f,%.0f\n",
           (int)dock, tiles, shelf.x, shelf.y, shelf.w, shelf.h, n, wids[0], rects[0].x, rects[0].y,
           rects[0].w, rects[0].h);
    return 0;
}

int main(int argc, char **argv) {
    mach_port_t server = lookup(CA_RENDER_SERVICE_NAME);
    uint32_t wids[MAX_MATCH], again[MAX_MATCH];
    rect_t rects[MAX_MATCH];
    int n = 0;
    if (server == MACH_PORT_NULL) {
        printf("DOCK-WINDOW FAIL: no window server\n");
        return 1;
    }
    if (check(server, wids, &n) != 0) {
        (void)find_windows(server, NULL, again, rects, 1);
        return 1;
    }
    if (argc < 2 || strcmp(argv[1], "--test-offscreen") != 0)
        return 0;
    int hidden = 1;
    for (int i = 0; i < n; i++)
        hidden &= wm_action(server, wids[i], CA_WM_ACT_MINIMIZE) == 0;
    int rejected = check(server, again, NULL) != 0;
    for (int i = 0; i < n; i++)
        (void)wm_action(server, wids[i], CA_WM_ACT_DEMINIATURIZE);
    /* The window returns when the server's restore animation ends. */
    for (int tries = 0; tries < 50 && find_windows(server, NULL, again, rects, 0) < n; tries++)
        usleep(100000);
    int restored = check(server, again, NULL) == 0;
    printf("DOCK-WINDOW-OFFSCREEN hidden=%d rejected=%d restored=%d\n", hidden, rejected, restored);
    return hidden && rejected && restored ? 0 : 1;
}

#endif
