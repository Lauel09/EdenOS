/* SPDX-License-Identifier: MPL-2.0
 * loginwindow.c -- EdenOS macOS-compatible graphical login screen, user
 * authentication, opt-in auto-login, and CoreServices session supervisor.
 *
 * Launched as a RunAtLoad LaunchDaemon (com.apple.loginwindow).
 * - Checks opt-in auto-login: kern.bootargs "eden_autologin=1" or
 *   /etc/eden-autologin or /tmp/eden-autologin (overridable via
 *   /tmp/eden-force-login).
 * - On interactive boots with live SkyLightServer, displays a macOS-style
 *   graphical login screen (user avatar, display name, masked password field,
 *   Sign In button) accepting live IOHID keyboard & pointer input, and
 *   authenticating via /etc/master.passwd / getpwnam / crypt().
 * - On login (or auto-login), transitions cleanly into the desktop session,
 *   sends CA_DESKTOP_ACT_SESSION_READY, and launches & supervises
 *   /System/Library/CoreServices/Dock.app and /System/Library/CoreServices/SystemUIServer
 *   with crash-restart isolation (restarting a crashed agent without disturbing
 *   running user apps).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <unistd.h>
#include <fcntl.h>
#include <pwd.h>
#include <errno.h>
#include <math.h>
#include <spawn.h>
#include <signal.h>
#include <pthread.h>
#include <sys/wait.h>
#include <sys/sysctl.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurface.h>
#include <IOKit/hid/IOHIDEvent.h>
#include <IOKit/hid/IOHIDEventTypes.h>
#include <IOKit/hid/IOHIDEventFieldDefs.h>
#include <IOKit/hid/IOHIDEventSystemClientPrivate.h>
#include <IOKit/hidsystem/IOHIDEventSystemClient.h>
#include <IOKit/hidsystem/IOHIDServiceClient.h>
#include "SkyLight/SkyLight.h"
#include "../SkyLightServer/CARenderProto.h"

extern char *crypt(const char *key, const char *salt);

/* Structured unified logging (libsystem_trace -> /var/run/logd.sock) */
typedef struct os_log_s *eden_os_log_t;
extern eden_os_log_t os_log_create(const char *subsystem, const char *category);
extern void _os_log_internal(void *dso, eden_os_log_t log, uint8_t type, const char *fmt, ...);
extern void _os_log_info(void *dso, eden_os_log_t log, const char *fmt, ...);
extern void _os_log_error(void *dso, eden_os_log_t log, const char *fmt, ...);
#define LW_LOG(fmt, ...)       _os_log_internal(NULL, g_oslog, 0x00, (fmt), ##__VA_ARGS__)
#define LW_LOG_INFO(fmt, ...)  _os_log_info(NULL, g_oslog, (fmt), ##__VA_ARGS__)
#define LW_LOG_ERROR(fmt, ...) _os_log_error(NULL, g_oslog, (fmt), ##__VA_ARGS__)

static eden_os_log_t g_oslog = NULL;
static volatile sig_atomic_t g_stop = 0;

static void on_sig(int sig)
{
    (void)sig;
    g_stop = 1;
}

static void *lw_ready_oslog_thread(void *arg)
{
    char *msg = (char *)arg;
    for (int i = 0; i < 200; i++) {
        if (access("/var/run/logd.sock", F_OK) == 0) {
            usleep(20000);
            LW_LOG("%s", msg);
            free(msg);
            return NULL;
        }
        usleep(50000);
    }
    LW_LOG("%s", msg);
    free(msg);
    return NULL;
}

static void lw_emit_ready_oslog(const char *msg)
{
    if (access("/var/run/logd.sock", F_OK) == 0) {
        LW_LOG("%s", msg);
        return;
    }
    char *copy = strdup(msg);
    if (!copy) {
        LW_LOG("%s", msg);
        return;
    }
    pthread_t th;
    if (pthread_create(&th, NULL, lw_ready_oslog_thread, copy) == 0) {
        pthread_detach(th);
    } else {
        LW_LOG("%s", copy);
        free(copy);
    }
}

/* ---- CARenderServer IPC helpers ---- */

static int send_desktop_control(mach_port_t srv, uint32_t action,
                                const char *label,
                                ca_msg_desktop_ctrl_rep_t *out_rep)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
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

    kern_return_t kr = mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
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

static int lw_win_set_surface(mach_port_t srv, uint32_t wid, IOSurfaceRef surf)
{
    mach_port_t sport = IOSurfaceCreateMachPort(surf);
    if (sport == MACH_PORT_NULL)
        return -1;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS) {
        mach_port_deallocate(mach_task_self(), sport);
        return -1;
    }
    ca_msg_win_set_surface_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS_COMPLEX |
        MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = srv;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_SET_SURFACE;
    req.body.msgh_descriptor_count = 1;
    req.surface_port.name = sport;
    req.surface_port.disposition = MACH_MSG_TYPE_COPY_SEND;
    req.surface_port.type = MACH_MSG_PORT_DESCRIPTOR;
    req.wid = wid;

    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                 sizeof(req), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL) == KERN_SUCCESS) {
        union { ca_msg_win_rep_t rep; unsigned char raw[128]; } rbuf;
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                     0, sizeof(rbuf), reply, 2000, MACH_PORT_NULL) == KERN_SUCCESS) {
            rc = rbuf.rep.status;
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    mach_port_deallocate(mach_task_self(), sport);
    return rc;
}

static void lw_win_flush_rect(mach_port_t srv, uint32_t wid, int x, int y, int w, int h)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return;
    ca_msg_win_flush_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND,
                                          MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = srv;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_FLUSH;
    req.wid = wid;
    req.dirty_x = x;
    req.dirty_y = y;
    req.dirty_w = w;
    req.dirty_h = h;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                 sizeof(req), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL) == KERN_SUCCESS) {
        union { ca_msg_win_rep_t rep; unsigned char raw[128]; } rbuf;
        (void)mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                       0, sizeof(rbuf), reply, 2000, MACH_PORT_NULL);
    }
    mach_port_destroy(mach_task_self(), reply);
}

static void lw_win_flush(mach_port_t srv, uint32_t wid, int w, int h)
{
    lw_win_flush_rect(srv, wid, 0, 0, w, h);
}

/* ---- Minimal crisp 5x7 bitmap font & 2D drawing for Login Card ---- */

static const uint8_t kFont5x7[96][7] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /* ' ' */
    {0x04,0x04,0x04,0x04,0x04,0x00,0x04}, /* '!' */
    {0x0A,0x0A,0x00,0x00,0x00,0x00,0x00}, /* '"' */
    {0x0A,0x1F,0x0A,0x0A,0x1F,0x0A,0x00}, /* '#' */
    {0x04,0x0F,0x14,0x0E,0x05,0x1E,0x04}, /* '$' */
    {0x18,0x19,0x02,0x04,0x08,0x13,0x03}, /* '%' */
    {0x0C,0x12,0x14,0x08,0x15,0x12,0x0D}, /* '&' */
    {0x04,0x04,0x00,0x00,0x00,0x00,0x00}, /* ''' */
    {0x02,0x04,0x08,0x08,0x08,0x04,0x02}, /* '(' */
    {0x08,0x04,0x02,0x02,0x02,0x04,0x08}, /* ')' */
    {0x00,0x04,0x15,0x0E,0x15,0x04,0x00}, /* '*' */
    {0x00,0x04,0x04,0x1F,0x04,0x04,0x00}, /* '+' */
    {0x00,0x00,0x00,0x00,0x00,0x04,0x08}, /* ',' */
    {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}, /* '-' */
    {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}, /* '.' */
    {0x01,0x01,0x02,0x04,0x08,0x10,0x10}, /* '/' */
    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, /* '0' */
    {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, /* '1' */
    {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}, /* '2' */
    {0x0E,0x11,0x01,0x06,0x01,0x11,0x0E}, /* '3' */
    {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, /* '4' */
    {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}, /* '5' */
    {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, /* '6' */
    {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, /* '7' */
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, /* '8' */
    {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}, /* '9' */
    {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00}, /* ':' */
    {0x00,0x0C,0x0C,0x00,0x0C,0x04,0x08}, /* ';' */
    {0x02,0x04,0x08,0x10,0x08,0x04,0x02}, /* '<' */
    {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00}, /* '=' */
    {0x08,0x04,0x02,0x01,0x02,0x04,0x08}, /* '>' */
    {0x0E,0x11,0x01,0x06,0x04,0x00,0x04}, /* '?' */
    {0x0E,0x11,0x17,0x15,0x17,0x10,0x0E}, /* '@' */
    {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, /* 'A' */
    {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, /* 'B' */
    {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, /* 'C' */
    {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}, /* 'D' */
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, /* 'E' */
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}, /* 'F' */
    {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, /* 'G' */
    {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}, /* 'H' */
    {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, /* 'I' */
    {0x07,0x02,0x02,0x02,0x02,0x12,0x0C}, /* 'J' */
    {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, /* 'K' */
    {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}, /* 'L' */
    {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, /* 'M' */
    {0x11,0x19,0x15,0x13,0x11,0x11,0x11}, /* 'N' */
    {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, /* 'O' */
    {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}, /* 'P' */
    {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, /* 'Q' */
    {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}, /* 'R' */
    {0x0E,0x11,0x10,0x0E,0x01,0x11,0x0E}, /* 'S' */
    {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, /* 'T' */
    {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, /* 'U' */
    {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}, /* 'V' */
    {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, /* 'W' */
    {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}, /* 'X' */
    {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, /* 'Y' */
    {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}, /* 'Z' */
    {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E}, /* '[' */
    {0x10,0x10,0x08,0x04,0x02,0x01,0x01}, /* '\' */
    {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E}, /* ']' */
    {0x04,0x0A,0x11,0x00,0x00,0x00,0x00}, /* '^' */
    {0x00,0x00,0x00,0x00,0x00,0x00,0x1F}, /* '_' */
    {0x08,0x04,0x00,0x00,0x00,0x00,0x00}, /* '`' */
    {0x00,0x00,0x0E,0x01,0x0F,0x11,0x0F}, /* 'a' */
    {0x10,0x10,0x1E,0x11,0x11,0x11,0x1E}, /* 'b' */
    {0x00,0x00,0x0E,0x10,0x10,0x11,0x0E}, /* 'c' */
    {0x01,0x01,0x0F,0x11,0x11,0x11,0x0F}, /* 'd' */
    {0x00,0x00,0x0E,0x11,0x1F,0x10,0x0E}, /* 'e' */
    {0x06,0x08,0x1C,0x08,0x08,0x08,0x08}, /* 'f' */
    {0x00,0x00,0x0F,0x11,0x0F,0x01,0x0E}, /* 'g' */
    {0x10,0x10,0x1E,0x11,0x11,0x11,0x11}, /* 'h' */
    {0x04,0x00,0x0C,0x04,0x04,0x04,0x0E}, /* 'i' */
    {0x02,0x00,0x06,0x02,0x02,0x12,0x0C}, /* 'j' */
    {0x10,0x10,0x12,0x14,0x18,0x14,0x12}, /* 'k' */
    {0x0C,0x04,0x04,0x04,0x04,0x04,0x0E}, /* 'l' */
    {0x00,0x00,0x1A,0x15,0x15,0x15,0x15}, /* 'm' */
    {0x00,0x00,0x1E,0x11,0x11,0x11,0x11}, /* 'n' */
    {0x00,0x00,0x0E,0x11,0x11,0x11,0x0E}, /* 'o' */
    {0x00,0x00,0x1E,0x11,0x1E,0x10,0x10}, /* 'p' */
    {0x00,0x00,0x0F,0x11,0x0F,0x01,0x01}, /* 'q' */
    {0x00,0x00,0x16,0x19,0x10,0x10,0x10}, /* 'r' */
    {0x00,0x00,0x0F,0x10,0x0E,0x01,0x1E}, /* 's' */
    {0x08,0x08,0x1C,0x08,0x08,0x09,0x06}, /* 't' */
    {0x00,0x00,0x11,0x11,0x11,0x13,0x0D}, /* 'u' */
    {0x00,0x00,0x11,0x11,0x11,0x0A,0x04}, /* 'v' */
    {0x00,0x00,0x11,0x11,0x15,0x15,0x0A}, /* 'w' */
    {0x00,0x00,0x11,0x0A,0x04,0x0A,0x11}, /* 'x' */
    {0x00,0x00,0x11,0x11,0x0F,0x01,0x0E}, /* 'y' */
    {0x00,0x00,0x1F,0x02,0x04,0x08,0x1F}, /* 'z' */
};

static inline void put_px(uint8_t *base, size_t bpr, int w, int h,
                          int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    uint32_t *row = (uint32_t *)(base + (size_t)y * bpr);
    if (a == 255) {
        row[x] = ((uint32_t)255 << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
    } else if (a > 0) {
        uint32_t dst = row[x];
        uint32_t dr = (dst >> 16) & 0xFF, dg = (dst >> 8) & 0xFF, db = dst & 0xFF;
        uint32_t da = (dst >> 24) & 0xFF;
        uint32_t ia = 255u - a;
        uint32_t or_ = (r * a + dr * ia) / 255u;
        uint32_t og_ = (g * a + dg * ia) / 255u;
        uint32_t ob_ = (b * a + db * ia) / 255u;
        uint32_t oa_ = a + (da * ia) / 255u;
        row[x] = (oa_ << 24) | (or_ << 16) | (og_ << 8) | ob_;
    }
}

static void fill_rrect(uint8_t *base, size_t bpr, int w, int h,
                       int rx, int ry, int rw, int rh, int rad,
                       uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    for (int y = ry; y < ry + rh; y++) {
        for (int x = rx; x < rx + rw; x++) {
            int dx = 0, dy = 0;
            if (x < rx + rad) dx = (rx + rad) - x;
            else if (x >= rx + rw - rad) dx = x - (rx + rw - rad - 1);
            if (y < ry + rad) dy = (ry + rad) - y;
            else if (y >= ry + rh - rad) dy = y - (ry + rh - rad - 1);
            if (dx * dx + dy * dy <= rad * rad)
                put_px(base, bpr, w, h, x, y, r, g, b, a);
        }
    }
}

static void fill_circle(uint8_t *base, size_t bpr, int w, int h,
                        int cx, int cy, int rad,
                        uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    for (int y = cy - rad; y <= cy + rad; y++) {
        for (int x = cx - rad; x <= cx + rad; x++) {
            int dx = x - cx, dy = y - cy;
            if (dx * dx + dy * dy <= rad * rad)
                put_px(base, bpr, w, h, x, y, r, g, b, a);
        }
    }
}

static void draw_text(uint8_t *base, size_t bpr, int w, int h,
                      int x, int y, const char *s, int scale,
                      uint8_t r, uint8_t g, uint8_t b)
{
    if (!s) return;
    int cx = x;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        unsigned char ch = *p;
        if (ch < 32 || ch > 122) ch = '?';
        const uint8_t *rows = kFont5x7[ch - 32];
        for (int row = 0; row < 7; row++) {
            for (int col = 0; col < 5; col++) {
                if (rows[row] & (1u << (4 - col))) {
                    for (int sy = 0; sy < scale; sy++)
                        for (int sx = 0; sx < scale; sx++)
                            put_px(base, bpr, w, h, cx + col * scale + sx, y + row * scale + sy, r, g, b, 255);
                }
            }
        }
        cx += 6 * scale;
    }
}

/* ---- Local user DB / shadow authentication ---- */

static void lw_pick_login_user(char *out_user, size_t ulen,
                               char *out_gecos, size_t glen)
{
    strncpy(out_user, "root", ulen - 1);
    out_user[ulen - 1] = '\0';
    strncpy(out_gecos, "System Administrator", glen - 1);
    out_gecos[glen - 1] = '\0';

    FILE *fu = fopen("/etc/eden-login-user", "r");
    if (fu != NULL) {
        char buf[64];
        if (fgets(buf, sizeof(buf), fu) != NULL) {
            char *nl = strpbrk(buf, "\r\n \t");
            if (nl) *nl = '\0';
            if (buf[0] != '\0') {
                strncpy(out_user, buf, ulen - 1);
                out_user[ulen - 1] = '\0';
            }
        }
        fclose(fu);
    }

    struct passwd *pw = getpwnam(out_user);
    if (pw != NULL && pw->pw_gecos != NULL && pw->pw_gecos[0] != '\0') {
        strncpy(out_gecos, pw->pw_gecos, glen - 1);
        out_gecos[glen - 1] = '\0';
    }
}

/* Returns 1 if password authenticates against /etc/master.passwd or getpwnam, 0 otherwise. */
static int lw_authenticate_user(const char *username, const char *password)
{
    if (!username || !password) return 0;

    /* 1. Inspect /etc/master.passwd and /etc/eden-passwd (BSD/Darwin shadow DB) */
    const char *db_paths[2] = { "/etc/master.passwd", "/etc/eden-passwd" };
    for (int d = 0; d < 2; d++) {
        FILE *f = fopen(db_paths[d], "r");
        if (f == NULL) continue;
        char line[512];
        size_t ulen = strlen(username);
        while (fgets(line, sizeof(line), f) != NULL) {
            if (line[0] == '#' || line[0] == '\n') continue;
            if (strncmp(line, username, ulen) == 0 && line[ulen] == ':') {
                char *p1 = line + ulen + 1;
                char *p2 = strpbrk(p1, ":\r\n");
                if (p2 != NULL) *p2 = '\0';
                fclose(f);
                if (p1[0] == '\0')
                    return (password[0] == '\0') ? 1 : 0;
                if (strcmp(p1, "*") == 0 || strcmp(p1, "!") == 0)
                    return 0;
                char *c = crypt(password, p1);
                return (c != NULL && strcmp(c, p1) == 0) ? 1 : 0;
            }
        }
        fclose(f);
    }

    /* 2. Fallback to getpwnam() */
    struct passwd *pw = getpwnam(username);
    if (pw == NULL) return 0;
    if (pw->pw_passwd == NULL || pw->pw_passwd[0] == '\0')
        return (password[0] == '\0') ? 1 : 0;
    if (strcmp(pw->pw_passwd, "*") == 0 || strcmp(pw->pw_passwd, "!") == 0)
        return 0;
    char *c = crypt(password, pw->pw_passwd);
    return (c != NULL && strcmp(c, pw->pw_passwd) == 0) ? 1 : 0;
}

static int lw_should_autologin(void)
{
    if (access("/tmp/eden-force-login", F_OK) == 0 ||
        access("/etc/eden-force-login", F_OK) == 0)
        return 0;
    if (access("/etc/eden-autologin", F_OK) == 0 ||
        access("/tmp/eden-autologin", F_OK) == 0)
        return 1;
    char bootargs[512];
    size_t len = sizeof(bootargs) - 1;
    memset(bootargs, 0, sizeof(bootargs));
    if (sysctlbyname("kern.bootargs", bootargs, &len, NULL, 0) == 0) {
        if (strstr(bootargs, "eden_autologin=1") != NULL)
            return 1;
    }
    return 0;
}

/* ---- Graphical Login Window State & Event Loop ---- */

#define LW_CARD_W 384
#define LW_CARD_H 332
#define LW_SHADOW_PAD 12
#define LW_PASS_X 52
#define LW_PASS_Y 180
#define LW_PASS_W (LW_CARD_W - 104)
#define LW_PASS_H 36
#define LW_BTN_X  122
#define LW_BTN_Y  232
#define LW_BTN_W  140
#define LW_BTN_H  36

typedef struct lw_ui_state {
    mach_port_t carender;
    CGSConnectionID cid;
    CGSWindowID wid;
    IOSurfaceRef surf;
    int disp_w, disp_h;
    int win_x, win_y;
    char username[64];
    char gecos[128];
    char password[64];
    size_t pass_len;
    char status_msg[96];
    int status_is_err;
    int shift_down;
    int cur_x, cur_y;
    uint32_t prev_btn;
    uint64_t btn_senders[4];
    uint32_t btn_masks[4];
    int btn_sender_count;
    int pass_focused;
    int caret_visible;
    int btn_hover;
    int btn_pressed;
    int authenticated;
    CFRunLoopRef runloop;
} lw_ui_state_t;

static uint32_t lw_combine_buttons(lw_ui_state_t *ui, uint64_t sid, uint32_t mask)
{
    int idx = -1;
    for (int i = 0; i < ui->btn_sender_count; i++) {
        if (ui->btn_senders[i] == sid) { idx = i; break; }
    }
    if (idx < 0) {
        if (ui->btn_sender_count < 4) idx = ui->btn_sender_count++;
        else idx = 0;
        ui->btn_senders[idx] = sid;
    }
    ui->btn_masks[idx] = mask;
    uint32_t combined = 0;
    for (int i = 0; i < ui->btn_sender_count; i++)
        combined |= ui->btn_masks[i];
    return combined;
}

static uint32_t g_lw_card_bg[LW_CARD_W * LW_CARD_H];
static int g_lw_card_bg_ready = 0;

static void lw_build_card_bg(const char *username)
{
    int W = LW_CARD_W, H = LW_CARD_H;
    int pad = LW_SHADOW_PAD;
    int cw = W - pad * 2;
    int ch = H - pad * 2;
    uint8_t *bg = (uint8_t *)g_lw_card_bg;
    size_t bpr = (size_t)W * 4;

    memset(bg, 0, bpr * (size_t)H);

    /* Soft multi-layer ambient drop shadow */
    fill_rrect(bg, bpr, W, H, pad - 4, pad + 4, cw + 8, ch + 4, 24, 6, 10, 22, 36);
    fill_rrect(bg, bpr, W, H, pad - 2, pad + 2, cw + 4, ch + 2, 22, 8, 12, 26, 54);
    fill_rrect(bg, bpr, W, H, pad,     pad + 1, cw,     ch,     20, 10, 16, 32, 42);

    /* Frosted translucent glass rounded card + crisp specular outer rim */
    fill_rrect(bg, bpr, W, H, pad, pad, cw, ch, 20, 255, 255, 255, 195);
    fill_rrect(bg, bpr, W, H, pad + 1, pad + 1, cw - 2, ch - 2, 19, 240, 245, 253, 228);
    /* Subtle top glass luminance highlight */
    fill_rrect(bg, bpr, W, H, pad + 2, pad + 2, cw - 4, ch / 2, 18, 252, 254, 255, 72);

    /* Header brand label */
    draw_text(bg, bpr, W, H, (W - 6 * 6) / 2, pad + 14, "EdenOS", 1, 82, 98, 124);

    /* User avatar circle with crisp white ring + layered sapphire gradient disc */
    int acx = W / 2, acy = pad + 78;
    fill_circle(bg, bpr, W, H, acx, acy + 2, 42, 14, 24, 48, 52);
    fill_circle(bg, bpr, W, H, acx, acy, 41, 255, 255, 255, 232);
    fill_circle(bg, bpr, W, H, acx, acy, 38, 30, 108, 224, 255);
    fill_circle(bg, bpr, W, H, acx, acy + 5, 32, 62, 152, 248, 196);
    fill_circle(bg, bpr, W, H, acx - 8, acy - 12, 18, 130, 198, 255, 68);
    char init_str[2] = { 'U', '\0' };
    if (username[0] >= 'a' && username[0] <= 'z')
        init_str[0] = (char)(username[0] - 'a' + 'A');
    else if (username[0] != '\0')
        init_str[0] = username[0];
    draw_text(bg, bpr, W, H, acx - 10, acy - 14, init_str, 4, 255, 255, 255);

    /* User display name (crisp scaled 2x) */
    int ulen = (int)strlen(username);
    draw_text(bg, bpr, W, H, (W - ulen * 12) / 2, pad + 132, username, 2, 20, 28, 44);

    g_lw_card_bg_ready = 1;
}

static void lw_render_card_rect(lw_ui_state_t *ui, int dx, int dy, int dw, int dh)
{
    if (!ui || !ui->surf) return;
    if (!g_lw_card_bg_ready)
        lw_build_card_bg(ui->username);
    if (IOSurfaceLock(ui->surf, 0, NULL) != KERN_SUCCESS) return;
    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(ui->surf);
    size_t bpr = IOSurfaceGetBytesPerRow(ui->surf);
    int W = LW_CARD_W, H = LW_CARD_H;

    int pass_only = (dx == LW_PASS_X && dy == LW_PASS_Y &&
                     dw == LW_PASS_W && dh == LW_PASS_H);
    int rx0 = pass_only ? (LW_PASS_X - 4) : 0;
    int ry0 = pass_only ? (LW_PASS_Y - 4) : 0;
    int rx1 = pass_only ? (LW_PASS_X + LW_PASS_W + 4) : W;
    int ry1 = pass_only ? (LW_PASS_Y + LW_PASS_H + 4) : H;
    if (rx0 < 0) rx0 = 0;
    if (ry0 < 0) ry0 = 0;
    if (rx1 > W) rx1 = W;
    if (ry1 > H) ry1 = H;

    /* Fast blit of cached static glass card backdrop for the dirty rows */
    size_t row_bytes = (size_t)(rx1 - rx0) * 4;
    for (int y = ry0; y < ry1; y++) {
        memcpy(base + (size_t)y * bpr + (size_t)rx0 * 4,
               &g_lw_card_bg[y * W + rx0], row_bytes);
    }

    /* Rounded pill password input field with active focus ring */
    int fx = LW_PASS_X, fy = LW_PASS_Y, fw = LW_PASS_W, fh = LW_PASS_H;
    int fr = fh / 2;
    if (ui->pass_focused) {
        fill_rrect(base, bpr, W, H, fx - 3, fy - 3, fw + 6, fh + 6, fr + 3, 56, 142, 248, 110);
        fill_rrect(base, bpr, W, H, fx - 1, fy - 1, fw + 2, fh + 2, fr + 1, 38, 126, 236, 255);
    } else {
        fill_rrect(base, bpr, W, H, fx - 1, fy - 1, fw + 2, fh + 2, fr + 1, 172, 184, 202, 220);
    }
    fill_rrect(base, bpr, W, H, fx, fy, fw, fh, fr, 255, 255, 255, 248);

    int caret_x = fx + 16;
    if (ui->pass_len == 0) {
        draw_text(base, bpr, W, H, fx + 16, fy + 14, "Enter Password", 1, 142, 152, 170);
        caret_x = fx + 14;
    } else {
        size_t dots = ui->pass_len > 22 ? 22 : ui->pass_len;
        for (size_t i = 0; i < dots; i++) {
            fill_circle(base, bpr, W, H, fx + 18 + (int)i * 11, fy + fh / 2, 3, 24, 32, 48, 255);
        }
        caret_x = fx + 18 + (int)dots * 11;
    }
    /* Blinking text caret when password field is focused */
    if (ui->pass_focused && ui->caret_visible && caret_x < fx + fw - 12) {
        fill_rrect(base, bpr, W, H, caret_x, fy + 9, 2, fh - 18, 1, 34, 118, 232, 255);
    }

    if (!pass_only) {
        /* Styled rounded pill Sign In button with hover & press feedback */
        int bx = LW_BTN_X, by = LW_BTN_Y, bw = LW_BTN_W, bh = LW_BTN_H;
        uint8_t br = 34, bg = 122, bb = 232;
        if (ui->btn_pressed) { br = 22; bg = 94; bb = 196; }
        else if (ui->btn_hover) { br = 52; bg = 140; bb = 248; }
        fill_rrect(base, bpr, W, H, bx, by + 2, bw, bh, bh / 2, 16, 48, 112, 72);
        fill_rrect(base, bpr, W, H, bx, by, bw, bh, bh / 2, br, bg, bb, 255);
        /* Top glossy highlight */
        fill_rrect(base, bpr, W, H, bx + 4, by + 2, bw - 8, bh / 2 - 2, (bh / 2) - 2, 255, 255, 255, 36);
        draw_text(base, bpr, W, H, bx + (bw - 7 * 12) / 2 + 4, by + 11, "Sign In", 2, 255, 255, 255);

        /* Inline status / error pill */
        if (ui->status_msg[0] != '\0') {
            int slen = (int)strlen(ui->status_msg);
            int tw = slen * 6;
            int sx = (W - tw) / 2;
            int sy = LW_BTN_Y + LW_BTN_H + 16;
            if (ui->status_is_err) {
                fill_rrect(base, bpr, W, H, sx - 10, sy - 5, tw + 20, 17, 8, 232, 58, 58, 36);
                draw_text(base, bpr, W, H, sx, sy, ui->status_msg, 1, 196, 36, 44);
            } else {
                fill_rrect(base, bpr, W, H, sx - 10, sy - 5, tw + 20, 17, 8, 38, 168, 96, 36);
                draw_text(base, bpr, W, H, sx, sy, ui->status_msg, 1, 24, 128, 72);
            }
        }
    }

    IOSurfaceUnlock(ui->surf, 0, NULL);
    lw_win_flush_rect(ui->carender, ui->wid, rx0, ry0, rx1 - rx0, ry1 - ry0);
}

static void lw_render_card(lw_ui_state_t *ui)
{
    lw_render_card_rect(ui, 0, 0, LW_CARD_W, LW_CARD_H);
}

static void lw_try_submit(lw_ui_state_t *ui)
{
    ui->password[ui->pass_len] = '\0';
    if (lw_authenticate_user(ui->username, ui->password)) {
        fprintf(stderr, "LOGINWINDOW: authenticated user=%s\n", ui->username);
        LW_LOG_INFO("authenticated user=%s", ui->username);
        snprintf(ui->status_msg, sizeof(ui->status_msg), "Signing in...");
        ui->status_is_err = 0;
        ui->btn_pressed = 0;
        lw_render_card(ui);
        ui->authenticated = 1;
        if (ui->runloop) CFRunLoopStop(ui->runloop);
    } else {
        fprintf(stderr, "LOGINWINDOW: auth failed for user=%s\n", ui->username);
        LW_LOG_ERROR("authentication failed for user=%s", ui->username);
        memset(ui->password, 0, sizeof(ui->password));
        ui->pass_len = 0;
        ui->pass_focused = 1;
        ui->caret_visible = 1;
        ui->btn_pressed = 0;
        snprintf(ui->status_msg, sizeof(ui->status_msg), "Incorrect password");
        ui->status_is_err = 1;
        lw_render_card(ui);
    }
}

static char hid_usage_to_ascii(CFIndex usage, int shift)
{
    if (usage >= 0x04 && usage <= 0x1D) {
        char c = (char)('a' + (usage - 0x04));
        return shift ? (char)(c - 'a' + 'A') : c;
    }
    if (usage >= 0x1E && usage <= 0x26) {
        static const char *sh = "!@#$%^&*(";
        return shift ? sh[usage - 0x1E] : (char)('1' + (usage - 0x1E));
    }
    if (usage == 0x27) return shift ? ')' : '0';
    if (usage == 0x2C) return ' ';
    if (usage == 0x2D) return shift ? '_' : '-';
    if (usage == 0x2E) return shift ? '+' : '=';
    if (usage == 0x37) return shift ? '>' : '.';
    if (usage == 0x38) return shift ? '?' : '/';
    return 0;
}

static void lw_hid_cb(void *target, void *refcon, void *sender, IOHIDEventRef event)
{
    (void)target; (void)sender;
    lw_ui_state_t *ui = (lw_ui_state_t *)refcon;
    IOHIDEventRef ev = event;
    if (!ui || !ev || ui->authenticated) return;

    IOHIDEventType type = IOHIDEventGetType(ev);
    if (type == kIOHIDEventTypeKeyboard) {
        CFIndex usage = IOHIDEventGetIntegerValue(ev, kIOHIDEventFieldKeyboardUsage);
        CFIndex down = IOHIDEventGetIntegerValue(ev, kIOHIDEventFieldKeyboardDown);
        if (usage == 0xE1 || usage == 0xE5) {
            ui->shift_down = down ? 1 : 0;
            return;
        }
        if (!down) return;
        if (usage == 0x28 || usage == 0x58) { /* Return / Keypad Enter */
            lw_try_submit(ui);
            return;
        }
        if (!ui->pass_focused) {
            ui->pass_focused = 1;
            ui->caret_visible = 1;
        }
        if (usage == 0x2A) { /* Backspace */
            if (ui->pass_len > 0) {
                int had_status = (ui->status_msg[0] != '\0');
                ui->pass_len--;
                ui->password[ui->pass_len] = '\0';
                ui->status_msg[0] = '\0';
                ui->caret_visible = 1;
                if (had_status)
                    lw_render_card(ui);
                else
                    lw_render_card_rect(ui, LW_PASS_X, LW_PASS_Y, LW_PASS_W, LW_PASS_H);
            }
            return;
        }
        char ch = hid_usage_to_ascii(usage, ui->shift_down);
        if (ch != 0 && ui->pass_len + 1 < sizeof(ui->password)) {
            int had_status = (ui->status_msg[0] != '\0');
            ui->password[ui->pass_len++] = ch;
            ui->password[ui->pass_len] = '\0';
            ui->status_msg[0] = '\0';
            ui->caret_visible = 1;
            if (had_status)
                lw_render_card(ui);
            else
                lw_render_card_rect(ui, LW_PASS_X, LW_PASS_Y, LW_PASS_W, LW_PASS_H);
        }
    } else if (type == kIOHIDEventTypePointer) {
        double rx = IOHIDEventGetDoubleValue(ev, kIOHIDEventFieldPointerX);
        double ry = IOHIDEventGetDoubleValue(ev, kIOHIDEventFieldPointerY);
        uint32_t btn = (uint32_t)IOHIDEventGetIntegerValue(ev, kIOHIDEventFieldPointerButtonMask);
        uint64_t sid = IOHIDEventGetSenderID(ev);
        if (rx >= 0.0 && rx <= 1.0 && ry >= 0.0 && ry <= 1.0 && (rx != 0.0 || ry != 0.0)) {
            ui->cur_x = (int)llround(rx * (double)ui->disp_w);
            ui->cur_y = (int)llround(ry * (double)ui->disp_h);
        } else if (rx != 0.0 || ry != 0.0) {
            ui->cur_x += (int)llround(rx);
            ui->cur_y += (int)llround(ry);
            if (ui->cur_x < 0) ui->cur_x = 0;
            if (ui->cur_y < 0) ui->cur_y = 0;
            if (ui->cur_x >= ui->disp_w) ui->cur_x = ui->disp_w - 1;
            if (ui->cur_y >= ui->disp_h) ui->cur_y = ui->disp_h - 1;
        }
        uint32_t combined = lw_combine_buttons(ui, sid, btn);
        int left_down = (combined & 1u) && !(ui->prev_btn & 1u);
        int left_up   = !(combined & 1u) && (ui->prev_btn & 1u);
        ui->prev_btn = combined;

        if (left_down || left_up) {
            /* Sync authoritative cursor position from SkyLightServer so clicks
             * match the visible cursor for both tablet and relative mouse. */
            ca_msg_desktop_ctrl_rep_t qrep;
            memset(&qrep, 0, sizeof(qrep));
            if (send_desktop_control(ui->carender, CA_DESKTOP_ACT_QUERY, "", &qrep) == 0) {
                ui->cur_x = qrep.cursor_x;
                ui->cur_y = qrep.cursor_y;
            }
        }

        int lx = ui->cur_x - ui->win_x;
        int ly = ui->cur_y - ui->win_y;
        int in_btn = (lx >= LW_BTN_X && lx <= LW_BTN_X + LW_BTN_W &&
                      ly >= LW_BTN_Y && ly <= LW_BTN_Y + LW_BTN_H);
        int in_pass = (lx >= LW_PASS_X - 4 && lx <= LW_PASS_X + LW_PASS_W + 4 &&
                       ly >= LW_PASS_Y - 4 && ly <= LW_PASS_Y + LW_PASS_H + 4);
        int need_redraw = 0;
        int btn_only_redraw = 0;

        if (in_btn != ui->btn_hover) {
            ui->btn_hover = in_btn;
            btn_only_redraw = 1;
        }
        if (left_down) {
            if (in_pass) {
                if (!ui->pass_focused) {
                    ui->pass_focused = 1;
                    ui->caret_visible = 1;
                    need_redraw = 1;
                }
            } else if (in_btn) {
                ui->btn_pressed = 1;
                lw_render_card_rect(ui, LW_BTN_X - 4, LW_BTN_Y - 4, LW_BTN_W + 8, LW_BTN_H + 8);
                lw_try_submit(ui);
                return;
            } else if (ui->pass_focused) {
                ui->pass_focused = 0;
                need_redraw = 1;
            }
        } else if (left_up && ui->btn_pressed) {
            ui->btn_pressed = 0;
            btn_only_redraw = 1;
        }

        if (need_redraw)
            lw_render_card(ui);
        else if (btn_only_redraw)
            lw_render_card_rect(ui, LW_BTN_X - 4, LW_BTN_Y - 4, LW_BTN_W + 8, LW_BTN_H + 8);
    }
}

static int lw_run_graphical_login(mach_port_t carender, char *out_user, size_t ulen)
{
    ca_msg_desktop_ctrl_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    send_desktop_control(carender, CA_DESKTOP_ACT_LOGIN_SCREEN, "Login", &rep);

    int dw = rep.disp_width ? (int)rep.disp_width : (int)CA_DEFAULT_DISP_WIDTH;
    int dh = rep.disp_height ? (int)rep.disp_height : (int)CA_DEFAULT_DISP_HEIGHT;

    lw_ui_state_t ui;
    memset(&ui, 0, sizeof(ui));
    ui.carender = carender;
    ui.disp_w = dw;
    ui.disp_h = dh;
    ui.win_x = (dw - LW_CARD_W) / 2;
    ui.win_y = (dh - LW_CARD_H) / 2;
    ui.cur_x = dw / 2;
    ui.cur_y = dh / 2;
    ui.pass_focused = 1;
    ui.caret_visible = 1;
    lw_pick_login_user(ui.username, sizeof(ui.username), ui.gecos, sizeof(ui.gecos));

    ui.cid = SLSMainConnectionID();
    CGRect localR = CGRectMake(0, 0, LW_CARD_W, LW_CARD_H);
    CGSRegionRef rgn = NULL;
    if (ui.cid == 0 || SLSNewRegionWithRect(&localR, &rgn) != kSLSErrorSuccess || !rgn) {
        fprintf(stderr, "LOGINWINDOW: failed to create SkyLight login region\n");
        return -1;
    }
    if (SLSNewWindow(ui.cid, 2, (float)ui.win_x, (float)ui.win_y, rgn, &ui.wid) != kSLSErrorSuccess || ui.wid == 0) {
        SLSReleaseRegion(rgn);
        fprintf(stderr, "LOGINWINDOW: failed to create SkyLight login window\n");
        return -1;
    }
    SLSReleaseRegion(rgn);

    /* Create BGRA IOSurface backing store */
    int w = LW_CARD_W, h = LW_CARD_H, bpe = 4, bpr = w * bpe;
    int pf = (int)0x42475241; /* 'BGRA' */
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
    ui.surf = IOSurfaceCreate(props);
    CFRelease(nW); CFRelease(nH); CFRelease(nBPE); CFRelease(nBPR); CFRelease(nPF);
    CFRelease(props);

    if (!ui.surf || lw_win_set_surface(carender, ui.wid, ui.surf) != 0) {
        fprintf(stderr, "LOGINWINDOW: failed to attach IOSurface to login window\n");
        if (ui.surf) CFRelease(ui.surf);
        return -1;
    }

    SLSOrderWindow(ui.cid, ui.wid, kCGSOrderAbove, 0);
    lw_render_card(&ui);

    FILE *fm = fopen("/tmp/loginwindow.ui", "w");
    if (fm) {
        fprintf(fm, "login_ui=1 user=%s x=%d y=%d w=%d h=%d btn_x=%d btn_y=%d\n",
                ui.username, ui.win_x, ui.win_y, LW_CARD_W, LW_CARD_H,
                ui.win_x + LW_BTN_X + LW_BTN_W / 2, ui.win_y + LW_BTN_Y + LW_BTN_H / 2);
        fclose(fm);
    }
    fprintf(stderr, "LOGINWINDOW: login screen ready user=%s rect=(%d,%d %dx%d) btn=(%d,%d)\n",
            ui.username, ui.win_x, ui.win_y, LW_CARD_W, LW_CARD_H,
            ui.win_x + LW_BTN_X + LW_BTN_W / 2, ui.win_y + LW_BTN_Y + LW_BTN_H / 2);
    LW_LOG_INFO("login screen ready user=%s", ui.username);

    IOHIDEventSystemClientRef hid = NULL;
    for (int i = 0; i < 40 && hid == NULL && !g_stop; i++) {
        hid = IOHIDEventSystemClientCreateWithType(
            kCFAllocatorDefault, kIOHIDEventSystemClientTypeMonitor, NULL);
        if (!hid) usleep(100000);
    }
    ui.runloop = CFRunLoopGetCurrent();
    if (hid != NULL) {
        IOHIDEventSystemClientRegisterEventCallback(hid, lw_hid_cb, NULL, &ui);
        IOHIDEventSystemClientScheduleWithRunLoop(hid, ui.runloop, kCFRunLoopDefaultMode);
    }

    struct timespec last_blink;
    clock_gettime(CLOCK_MONOTONIC, &last_blink);
    while (!ui.authenticated && !g_stop) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.15, true);
        if (!ui.authenticated && ui.pass_focused) {
            struct timespec now;
            clock_gettime(CLOCK_MONOTONIC, &now);
            long ms = (now.tv_sec - last_blink.tv_sec) * 1000L +
                      (now.tv_nsec - last_blink.tv_nsec) / 1000000L;
            if (ms >= 550) {
                last_blink = now;
                ui.caret_visible = !ui.caret_visible;
                lw_render_card_rect(&ui, LW_PASS_X, LW_PASS_Y, LW_PASS_W, LW_PASS_H);
            }
        }
    }

    if (hid != NULL) {
        IOHIDEventSystemClientUnscheduleWithRunLoop(hid, ui.runloop, kCFRunLoopDefaultMode);
        CFRelease(hid);
    }
    SLSOrderWindow(ui.cid, ui.wid, kCGSOrderOut, 0);
    if (ui.surf) CFRelease(ui.surf);
    unlink("/tmp/loginwindow.ui");

    if (ui.authenticated) {
        strncpy(out_user, ui.username, ulen - 1);
        out_user[ulen - 1] = '\0';
        return 0;
    }
    return -1;
}

/* ---- Session Agent Supervision & Crash Isolation ---- */

static void write_ready_marker(const char *path, const char *user,
                               uint32_t dw, uint32_t dh, uint32_t seq)
{
    FILE *f = fopen(path, "w");
    if (f == NULL) return;
    fprintf(f, "ready=1 pid=%d user=%s disp=%ux%u seq=%u\n",
            (int)getpid(), user ? user : "root", dw, dh, seq);
    fclose(f);
}

static pid_t spawn_session_agent(const char *path, const char *log_path, const char *user)
{
    if (access(path, X_OK) != 0)
        return -1;

    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO, log_path,
                                     O_WRONLY | O_CREAT | O_APPEND, 0644);
    posix_spawn_file_actions_addopen(&fa, STDERR_FILENO, log_path,
                                     O_WRONLY | O_CREAT | O_APPEND, 0644);

    char user_env[96], log_env[96];
    snprintf(user_env, sizeof(user_env), "USER=%s", user ? user : "root");
    snprintf(log_env, sizeof(log_env), "LOGNAME=%s", user ? user : "root");

    char *argv[] = { (char *)path, NULL };
    char *envp[] = {
        "HOME=/var/root",
        user_env,
        log_env,
        "SHELL=/bin/zsh",
        "TERM=xterm-256color",
        "LANG=en_US.UTF-8",
        "PATH=/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin",
        NULL
    };
    pid_t pid = -1;
    int rc = posix_spawn(&pid, path, &fa, NULL, argv, envp);
    posix_spawn_file_actions_destroy(&fa);
    if (rc == 0 && pid > 0) {
        fprintf(stderr, "LOGINWINDOW: launched session agent %s pid=%d\n", path, (int)pid);
        LW_LOG_INFO("launched session agent %s pid=%d", path, (int)pid);
        return pid;
    }
    fprintf(stderr, "LOGINWINDOW: failed to launch %s rc=%d\n", path, rc);
    return -1;
}

static pid_t launch_default_terminal(const char *user)
{
    const char *alacritty = "/Applications/Alacritty.app/Contents/MacOS/alacritty";
    if (access(alacritty, X_OK) != 0)
        return -1;
    int is_gate = (access("/usr/local/share/gate-cmds.sh", F_OK) == 0);
    int force_auto = (access("/etc/eden-auto-terminal", F_OK) == 0 ||
                      access("/tmp/eden-auto-terminal", F_OK) == 0 ||
                      getenv("EDEN_AUTO_TERMINAL") != NULL);
    if (is_gate && !force_auto)
        return -1;
    return spawn_session_agent(alacritty, "/tmp/alacritty-session.log", user);
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    g_oslog = os_log_create("com.apple.loginwindow", "session");
    setvbuf(stderr, NULL, _IONBF, 0);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGTERM, on_sig);
    signal(SIGINT, on_sig);

    mach_port_t self_svc = MACH_PORT_NULL;
    kern_return_t kr = bootstrap_check_in(bootstrap_port,
                                          "com.apple.loginwindow", &self_svc);
    fprintf(stderr, "LOGINWINDOW: checkin com.apple.loginwindow kr=%d port=%u\n",
            (int)kr, self_svc);
    LW_LOG_INFO("checkin com.apple.loginwindow kr=%d port=%u", (int)kr, self_svc);

    mach_port_t carender = MACH_PORT_NULL;
    for (int i = 0; i < 60 && !g_stop; i++) {
        kr = bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &carender);
        if (kr == KERN_SUCCESS && carender != MACH_PORT_NULL)
            break;
        usleep(250000);
    }

    if (carender == MACH_PORT_NULL) {
        fprintf(stderr, "LOGINWINDOW: CARenderServer unavailable; staying idle\n");
        LW_LOG_ERROR("CARenderServer unavailable; staying idle");
        lw_emit_ready_oslog("loginwindow ready state=idle carender=unavailable");
        write_ready_marker("/tmp/loginwindow.ready", "root", 0, 0, 0);
        while (!g_stop)
            sleep(30);
        return 0;
    }

    char session_user[64] = "root";
    if (lw_should_autologin()) {
        fprintf(stderr, "LOGINWINDOW: opt-in auto-login active (bypassing login prompt)\n");
        LW_LOG_INFO("opt-in auto-login active");
    } else {
        /* Interactive graphical login screen */
        if (lw_run_graphical_login(carender, session_user, sizeof(session_user)) != 0) {
            if (g_stop) {
                mach_port_deallocate(mach_task_self(), carender);
                return 0;
            }
            fprintf(stderr, "LOGINWINDOW: graphical login unavailable; falling back to root session\n");
        }
    }

    ca_msg_desktop_ctrl_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    int st = send_desktop_control(carender, CA_DESKTOP_ACT_SESSION_READY,
                                  "Desktop", &rep);
    fprintf(stderr, "LOGINWINDOW: desktop session ready st=%d user=%s "
            "disp=%ux%u cursor=%d,%d seq=%u crc=0x%08x\n",
            st, session_user, rep.disp_width, rep.disp_height,
            rep.cursor_x, rep.cursor_y, rep.present_seq, rep.frame_crc);
    {
        char ready_msg[256];
        snprintf(ready_msg, sizeof(ready_msg),
                 "loginwindow desktop session ready st=%d user=%s disp=%ux%u cursor=%d,%d seq=%u crc=0x%08x",
                 st, session_user, rep.disp_width, rep.disp_height,
                 rep.cursor_x, rep.cursor_y, rep.present_seq, rep.frame_crc);
        lw_emit_ready_oslog(ready_msg);
    }
    write_ready_marker("/tmp/loginwindow.ready", session_user,
                       rep.disp_width, rep.disp_height, rep.present_seq);
    write_ready_marker("/var/run/loginwindow.ready", session_user,
                       rep.disp_width, rep.disp_height, rep.present_seq);

    /* Launch & supervise CoreServices session agents with crash isolation */
    const char *dock_bin = "/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock";
    const char *sui_bin  = "/System/Library/CoreServices/SystemUIServer";
    pid_t dock_pid = spawn_session_agent(dock_bin, "/tmp/dock.log", session_user);
    pid_t sui_pid  = spawn_session_agent(sui_bin, "/tmp/systemuiserver.log", session_user);

    launch_default_terminal(session_user);

    /* Non-blocking agent supervisor + periodic clock refresh loop */
    int tick_acc = 0;
    while (!g_stop) {
        usleep(500000);
        if (g_stop) break;

        int status = 0;
        pid_t exited;
        while ((exited = waitpid(-1, &status, WNOHANG)) > 0) {
            if (exited == dock_pid) {
                fprintf(stderr, "LOGINWINDOW: Dock pid=%d exited status=%d; restarting isolated\n",
                        (int)exited, status);
                LW_LOG_ERROR("Dock pid=%d exited status=%d; restarting", (int)exited, status);
                usleep(250000);
                dock_pid = spawn_session_agent(dock_bin, "/tmp/dock.log", session_user);
            } else if (exited == sui_pid) {
                fprintf(stderr, "LOGINWINDOW: SystemUIServer pid=%d exited status=%d; restarting isolated\n",
                        (int)exited, status);
                LW_LOG_ERROR("SystemUIServer pid=%d exited status=%d; restarting", (int)exited, status);
                usleep(250000);
                sui_pid = spawn_session_agent(sui_bin, "/tmp/systemuiserver.log", session_user);
            }
        }

        tick_acc++;
        if (tick_acc >= 60) {
            tick_acc = 0;
            send_desktop_control(carender, CA_DESKTOP_ACT_TICK, NULL, NULL);
        }
    }

    mach_port_deallocate(mach_task_self(), carender);
    return 0;
}
