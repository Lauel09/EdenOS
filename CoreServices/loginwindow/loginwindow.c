/* SPDX-License-Identifier: MPL-2.0
 * loginwindow.c -- EdenOS macOS-compatible Login Screen, Modal Lock Screen,
 * Zero-Reboot Log Out, Clean Power Lifecycle, and Session Supervisor.
 *
 * Launched as a RunAtLoad LaunchDaemon (com.apple.loginwindow).
 *
 * Capabilities:
 * - Full-bleed macOS-style Login Screen with gradient wallpaper, crisp top
 *   clock + date, circular user avatar + display name, translucent password
 *   pill with masked dots, damped spring-shake on invalid password, and
 *   Restart / Shut Down action buttons.
 * - Password authentication strictly via /usr/libexec/eden-auth <user>
 *   (password passed over pipe/stdin, never argv), with /etc/master.passwd
 *   fallback only if /usr/libexec/eden-auth is absent.
 * - Preserves headless CI auto-login flags (eden_autologin=1 and
 *   eden.autologin=1 in kern.bootargs, /etc/eden-autologin, /tmp/eden-autologin),
 *   overridable by /tmp/eden-force-login or /etc/eden-force-login.
 * - Modal Lock Screen at shielding window level (kCGShieldingWindowLevel)
 *   triggered via /var/run/eden-loginwindow.sock (LOCK), SIGUSR1, or global
 *   HID shortcut Ctrl+Cmd+Q, keeping all running user apps alive underneath.
 * - Graceful repeatable zero-reboot Log Out via socket (LOGOUT) or SIGUSR2:
 *   pauses agent supervision, SIGTERMs session processes with a bounded grace
 *   window, invokes `launchctl bootout gui/<uid>`, and returns cleanly to the
 *   interactive login screen in < 1.5s.
 * - Clean Restart & Shut Down via /sbin/reboot and /sbin/poweroff.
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
#include <time.h>
#include <poll.h>
#include <spawn.h>
#include <signal.h>
#include <pthread.h>
#include <limits.h>
#include <dlfcn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/sysctl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <mach/mach.h>
#include <mach/notify.h>
#include <servers/bootstrap.h>
#include <notify.h>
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
#include <eden/HarmonyMetrics.h>
#include "HLSStyle.h"

extern char *crypt(const char *key, const char *salt);

/* Structured unified logging (libsystem_trace -> /var/run/logd.sock) */
typedef struct os_log_s *eden_os_log_t;
extern eden_os_log_t os_log_create(const char *subsystem, const char *category);
extern void _os_log_internal(void *dso, eden_os_log_t log, uint8_t type, const char *fmt, ...);
extern void _os_log_info(void *dso, eden_os_log_t log, const char *fmt, ...);
extern void _os_log_error(void *dso, eden_os_log_t log, const char *fmt, ...);
#define LW_LOG(fmt, ...) _os_log_internal(NULL, g_oslog, 0x00, (fmt), ##__VA_ARGS__)
#define LW_LOG_INFO(fmt, ...) _os_log_info(NULL, g_oslog, (fmt), ##__VA_ARGS__)
#define LW_LOG_ERROR(fmt, ...) _os_log_error(NULL, g_oslog, (fmt), ##__VA_ARGS__)

#define LW_CTRL_SOCK_PATH "/var/run/eden-loginwindow.sock"
#define LW_LOCK_NOTIFY_NAME "org.edenos.loginwindow.lockScreen"
#define LW_SKYLIGHT_STATE_NOTIFY "org.edenos.loginwindow.skyLightState"
#define LW_EDEN_AUTH_BIN "/usr/libexec/eden-auth"
#define LW_LAUNCHCTL_BIN "/bin/launchctl"
#define LW_REBOOT_BIN "/sbin/reboot"
#define LW_POWEROFF_BIN "/sbin/poweroff"
#define LW_DOCK_BIN "/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock"
#define LW_SUI_BIN "/System/Library/CoreServices/SystemUIServer"
#define LW_SHIELDING_LEVEL 2147483629 /* kCGShieldingWindowLevel */
#define LW_LOGIN_LEVEL 1000

typedef enum {
    LW_STATE_LOGIN = 0,
    LW_STATE_SESSION = 1,
    LW_STATE_LOCKED = 2,
    LW_STATE_LOGGING_OUT = 3,
    LW_STATE_POWERING = 4
} lw_state_t;

typedef enum {
    LW_ACTION_NONE = 0,
    LW_ACTION_AUTH_OK,
    LW_ACTION_LOCK,
    LW_ACTION_LOGOUT,
    LW_ACTION_RESTART,
    LW_ACTION_SHUTDOWN
} lw_action_t;

typedef enum {
    LW_CMD_NONE = 0,
    LW_CMD_AUTH,
    LW_CMD_LOCK,
    LW_CMD_LOGOUT,
    LW_CMD_RESTART,
    LW_CMD_SHUTDOWN,
    LW_CMD_QUITCANCEL
} lw_cmd_type_t;

typedef struct lw_cmd_req {
    lw_cmd_type_t type;
    pid_t peer_pid;
    uid_t peer_uid;
    char arg[128];
    int done;
    int orphaned;
    char reply[256];
    pthread_cond_t cond;
    struct lw_cmd_req *next;
} lw_cmd_req_t;

static eden_os_log_t g_oslog = NULL;
static volatile sig_atomic_t g_stop = 0;
static volatile sig_atomic_t g_sig_lock = 0;
static volatile sig_atomic_t g_sig_logout = 0;

/* Shared state protected by g_state_mu for lock-free STATUS queries */
static pthread_mutex_t g_state_mu = PTHREAD_MUTEX_INITIALIZER;
static lw_state_t g_state = LW_STATE_LOGIN;
static char g_cur_user[64] = "eden";
static uid_t g_cur_uid = 501;
static gid_t g_cur_gid = 20;
static uint32_t g_session_cycle = 0;
static uint32_t g_auth_failures = 0;
static long g_last_logout_ms = -1;
static pid_t g_dock_pid = -1;
static pid_t g_sui_pid = -1;
static pid_t g_term_pid = -1;
static lw_action_t g_pending_action = LW_ACTION_NONE;

/* Command queue & main-loop wakeup */
static pthread_mutex_t g_cmd_mu = PTHREAD_MUTEX_INITIALIZER;
static lw_cmd_req_t *g_cmd_head = NULL;
static lw_cmd_req_t *g_cmd_tail = NULL;
static int g_wake_pipe[2] = {-1, -1};
static CFRunLoopRef g_active_runloop = NULL;
static int g_ctrl_listen_fd = -1;
static int g_lock_notify_tok = -1;
static uint32_t g_last_disp_w = 0;
static uint32_t g_last_disp_h = 0;

/* SkyLightServer death notification, recovery owner state and crash backoff.
 * loginwindow is the one recovery owner: it watches the server's Mach service
 * send right with a dead-name notification, waits backoff when the server
 * keeps dying early, then sends the first desktop-control message to make
 * launchd start the fresh job. */
static mach_port_t g_srv_notify_port = MACH_PORT_NULL;
static pthread_mutex_t g_srv_mu = PTHREAD_MUTEX_INITIALIZER;
static mach_port_t g_srv_watched = MACH_PORT_NULL;
static int g_srv_dead = 0;
static int64_t g_srv_dead_ms = 0;
static int64_t g_srv_last_ready_ms = 0;
static int64_t g_srv_backoff_ms = 0;
static int g_srv_watcher_started = 0;
static int g_srv_state_tok = -1;
static uint64_t g_srv_state_gen = 0;

static void lw_server_publish_state(uint64_t state) {
    if (g_srv_state_tok >= 0)
        (void)notify_set_state(g_srv_state_tok, state);
}

static void lw_drain_lock_notify(void) {
    if (g_lock_notify_tok >= 0) {
        int chk = 0;
        (void)notify_check(g_lock_notify_tok, &chk);
    }
}

static void lw_cleanup_notify(void) {
    if (g_lock_notify_tok >= 0) {
        (void)notify_cancel(g_lock_notify_tok);
        g_lock_notify_tok = -1;
    }
}

static int64_t lw_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000LL);
}

static void lw_wake_main(void) {
    if (g_wake_pipe[1] >= 0) {
        char b = 'w';
        (void)write(g_wake_pipe[1], &b, 1);
    }
    CFRunLoopRef rl = g_active_runloop;
    if (rl != NULL)
        CFRunLoopStop(rl);
}

static void lw_drain_wake_pipe(void) {
    if (g_wake_pipe[0] < 0)
        return;
    char buf[64];
    while (read(g_wake_pipe[0], buf, sizeof(buf)) > 0) {
    }
}

static void on_sig(int sig) {
    if (sig == SIGUSR1) {
        g_sig_lock = 1;
    } else if (sig == SIGUSR2) {
        g_sig_logout = 1;
    } else {
        g_stop = 1;
    }
    if (g_wake_pipe[1] >= 0) {
        char b = 's';
        (void)write(g_wake_pipe[1], &b, 1);
    }
}

static const char *lw_state_name(lw_state_t st) {
    switch (st) {
    case LW_STATE_LOGIN:
        return "LOGIN";
    case LW_STATE_SESSION:
        return "SESSION";
    case LW_STATE_LOCKED:
        return "LOCKED";
    case LW_STATE_LOGGING_OUT:
        return "LOGGING_OUT";
    case LW_STATE_POWERING:
        return "POWERING";
    default:
        return "UNKNOWN";
    }
}

static void lw_set_state(lw_state_t st) {
    pthread_mutex_lock(&g_state_mu);
    g_state = st;
    pthread_mutex_unlock(&g_state_mu);
}

static const char *lw_action_name(lw_action_t action) {
    switch (action) {
    case LW_ACTION_LOGOUT:
        return "logout";
    case LW_ACTION_RESTART:
        return "restart";
    case LW_ACTION_SHUTDOWN:
        return "shutdown";
    default:
        return "none";
    }
}

static void lw_set_pending_action(lw_action_t action) {
    pthread_mutex_lock(&g_state_mu);
    g_pending_action = action;
    pthread_mutex_unlock(&g_state_mu);
}

static void *lw_ready_oslog_thread(void *arg) {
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

static void lw_emit_ready_oslog(const char *msg) {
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

/* ---- Control Socket Server (/var/run/eden-loginwindow.sock) ---- */

static void lw_cmd_enqueue_and_wait(pid_t peer_pid, uid_t peer_uid, lw_cmd_type_t type,
                                    const char *arg, char *out_reply, size_t rlen) {
    lw_cmd_req_t *req = (lw_cmd_req_t *)calloc(1, sizeof(*req));
    if (!req) {
        snprintf(out_reply, rlen, "ERR oom\n");
        return;
    }
    req->type = type;
    req->peer_pid = peer_pid;
    req->peer_uid = peer_uid;
    if (arg != NULL) {
        strncpy(req->arg, arg, sizeof(req->arg) - 1);
        req->arg[sizeof(req->arg) - 1] = '\0';
    }
    pthread_cond_init(&req->cond, NULL);

    pthread_mutex_lock(&g_cmd_mu);
    if (g_cmd_tail) {
        g_cmd_tail->next = req;
        g_cmd_tail = req;
    } else {
        g_cmd_head = g_cmd_tail = req;
    }
    lw_wake_main();

    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += 10;
    while (!req->done && !g_stop) {
        int rc = pthread_cond_timedwait(&req->cond, &g_cmd_mu, &ts);
        if (rc == ETIMEDOUT)
            break;
    }
    int should_free = 1;
    if (!req->done) {
        /* Unlink if still queued; if already popped by main thread, hand off ownership. */
        int unlinked = 0;
        lw_cmd_req_t **pp = &g_cmd_head;
        while (*pp) {
            if (*pp == req) {
                *pp = req->next;
                unlinked = 1;
                break;
            }
            pp = &(*pp)->next;
        }
        if (g_cmd_tail == req) {
            lw_cmd_req_t *cur = g_cmd_head;
            while (cur && cur->next)
                cur = cur->next;
            g_cmd_tail = cur;
        }
        if (!unlinked) {
            req->orphaned = 1;
            should_free = 0;
        }
        snprintf(out_reply, rlen, "ERR timeout\n");
    } else {
        strncpy(out_reply, req->reply, rlen - 1);
        out_reply[rlen - 1] = '\0';
    }
    pthread_mutex_unlock(&g_cmd_mu);
    if (should_free) {
        pthread_cond_destroy(&req->cond);
        free(req);
    }
}

static lw_cmd_req_t *lw_cmd_pop(void) {
    pthread_mutex_lock(&g_cmd_mu);
    lw_cmd_req_t *req = g_cmd_head;
    if (req) {
        g_cmd_head = req->next;
        if (!g_cmd_head)
            g_cmd_tail = NULL;
        req->next = NULL;
    }
    pthread_mutex_unlock(&g_cmd_mu);
    return req;
}

static void lw_cmd_complete(lw_cmd_req_t *req, const char *reply) {
    if (!req)
        return;
    pthread_mutex_lock(&g_cmd_mu);
    if (req->orphaned) {
        pthread_mutex_unlock(&g_cmd_mu);
        pthread_cond_destroy(&req->cond);
        free(req);
        return;
    }
    strncpy(req->reply, reply, sizeof(req->reply) - 1);
    req->reply[sizeof(req->reply) - 1] = '\0';
    req->done = 1;
    pthread_cond_signal(&req->cond);
    pthread_mutex_unlock(&g_cmd_mu);
}

static int lw_ctrl_peer_authorized(uid_t peer_uid) {
    /* Root may always control the session daemon. A non-root caller is only
     * allowed while its uid owns an active desktop session (including the lock
     * screen); there is no session at the login screen, so a process with no
     * login session cannot issue control commands. */
    if (peer_uid == 0)
        return 1;
    pthread_mutex_lock(&g_state_mu);
    lw_state_t st = g_state;
    uid_t session_uid = g_cur_uid;
    pthread_mutex_unlock(&g_state_mu);
    return ((st == LW_STATE_SESSION || st == LW_STATE_LOCKED) && peer_uid == session_uid);
}

static void *lw_ctrl_server_thread(void *arg) {
    (void)arg;
    while (!g_stop && g_ctrl_listen_fd >= 0) {
        struct pollfd pfd = {.fd = g_ctrl_listen_fd, .events = POLLIN};
        int pr = poll(&pfd, 1, 250);
        if (pr <= 0)
            continue;

        int cfd = accept(g_ctrl_listen_fd, NULL, NULL);
        if (cfd < 0)
            continue;

        struct timeval tv = {.tv_sec = 2, .tv_usec = 0};
        setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(cfd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

        uid_t peer_uid = (uid_t)-1;
        gid_t peer_gid = (gid_t)-1;
        if (getpeereid(cfd, &peer_uid, &peer_gid) != 0) {
            fprintf(stderr, "LOGINWINDOW: control socket getpeereid failed errno=%d\n", errno);
            close(cfd);
            continue;
        }
        pid_t peer_pid = -1;
        socklen_t peer_pid_len = sizeof(peer_pid);
        if (getsockopt(cfd, SOL_LOCAL, LOCAL_PEERPID, &peer_pid, &peer_pid_len) != 0)
            peer_pid = -1;

        char buf[256];
        ssize_t n = read(cfd, buf, sizeof(buf) - 1);
        if (n <= 0) {
            close(cfd);
            continue;
        }
        buf[n] = '\0';
        char *nl = strpbrk(buf, "\r\n");
        if (nl)
            *nl = '\0';

        char reply[256];
        if (!lw_ctrl_peer_authorized(peer_uid)) {
            fprintf(stderr, "LOGINWINDOW: control command denied for uid=%u gid=%u\n",
                    (unsigned)peer_uid, (unsigned)peer_gid);
            snprintf(reply, sizeof(reply), "ERR unauthorized\n");
        } else if (strcmp(buf, "STATUS") == 0) {
            pthread_mutex_lock(&g_state_mu);
            snprintf(reply, sizeof(reply),
                     "OK state=%s user=%s uid=%u cycle=%u locked=%d auth_failures=%u logout_ms=%ld "
                     "dock_pid=%d sui_pid=%d pid=%d pending=%s\n",
                     lw_state_name(g_state), g_cur_user, (unsigned)g_cur_uid, g_session_cycle,
                     (g_state == LW_STATE_LOCKED) ? 1 : 0, g_auth_failures, g_last_logout_ms,
                     (int)g_dock_pid, (int)g_sui_pid, (int)getpid(),
                     lw_action_name(g_pending_action));
            pthread_mutex_unlock(&g_state_mu);
        } else if (strcmp(buf, "LOCK") == 0) {
            lw_cmd_enqueue_and_wait(peer_pid, peer_uid, LW_CMD_LOCK, NULL, reply, sizeof(reply));
        } else if (strcmp(buf, "LOGOUT") == 0) {
            lw_cmd_enqueue_and_wait(peer_pid, peer_uid, LW_CMD_LOGOUT, NULL, reply, sizeof(reply));
        } else if (strcmp(buf, "RESTART") == 0) {
            lw_cmd_enqueue_and_wait(peer_pid, peer_uid, LW_CMD_RESTART, NULL, reply, sizeof(reply));
        } else if (strcmp(buf, "SHUTDOWN") == 0) {
            lw_cmd_enqueue_and_wait(peer_pid, peer_uid, LW_CMD_SHUTDOWN, NULL, reply,
                                    sizeof(reply));
        } else if (strcmp(buf, "QUITCANCEL") == 0) {
            lw_cmd_enqueue_and_wait(peer_pid, peer_uid, LW_CMD_QUITCANCEL, NULL, reply,
                                    sizeof(reply));
        } else if (strncmp(buf, "AUTH ", 5) == 0) {
            lw_cmd_enqueue_and_wait(peer_pid, peer_uid, LW_CMD_AUTH, buf + 5, reply, sizeof(reply));
        } else if (strncmp(buf, "UNLOCK ", 7) == 0) {
            lw_cmd_enqueue_and_wait(peer_pid, peer_uid, LW_CMD_AUTH, buf + 7, reply, sizeof(reply));
        } else if (strncmp(buf, "LOGIN ", 6) == 0) {
            lw_cmd_enqueue_and_wait(peer_pid, peer_uid, LW_CMD_AUTH, buf + 6, reply, sizeof(reply));
        } else {
            snprintf(reply, sizeof(reply), "ERR unknown_command\n");
        }

        (void)write(cfd, reply, strlen(reply));
        close(cfd);
    }
    return NULL;
}

static void lw_start_ctrl_server(void) {
    if (pipe(g_wake_pipe) == 0) {
        fcntl(g_wake_pipe[0], F_SETFL, O_NONBLOCK);
        fcntl(g_wake_pipe[1], F_SETFL, O_NONBLOCK);
    }

    mkdir("/var/run", 0755);
    unlink(LW_CTRL_SOCK_PATH);
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
        fprintf(stderr, "LOGINWINDOW: control socket() failed errno=%d\n", errno);
        return;
    }
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, LW_CTRL_SOCK_PATH, sizeof(addr.sun_path) - 1);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        fprintf(stderr, "LOGINWINDOW: control bind(%s) failed errno=%d\n", LW_CTRL_SOCK_PATH,
                errno);
        close(fd);
        return;
    }
    /* Session agents (Dock, SystemUIServer) run as the desktop user and use this
     * socket for Lock Screen / Log Out / Restart / Shut Down. */
    chmod(LW_CTRL_SOCK_PATH, 0666);
    if (listen(fd, 8) != 0) {
        fprintf(stderr, "LOGINWINDOW: control listen() failed errno=%d\n", errno);
        close(fd);
        return;
    }
    g_ctrl_listen_fd = fd;
    pthread_t th;
    if (pthread_create(&th, NULL, lw_ctrl_server_thread, NULL) == 0) {
        pthread_detach(th);
        fprintf(stderr, "LOGINWINDOW: control socket ready at %s\n", LW_CTRL_SOCK_PATH);
        LW_LOG_INFO("control socket ready at %s", LW_CTRL_SOCK_PATH);
    }
}

/* ---- CARenderServer IPC helpers ---- */

static int send_desktop_control_ex(mach_port_t srv, uint32_t action, const char *label,
                                   ca_msg_desktop_ctrl_rep_t *out_rep, int *out_port_dead) {
    if (out_port_dead != NULL)
        *out_port_dead = 0;
    if (srv == MACH_PORT_NULL) {
        if (out_port_dead != NULL)
            *out_port_dead = 1;
        return -1;
    }
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;

    ca_msg_desktop_ctrl_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = srv;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_DESKTOP_CONTROL;
    req.action = action;
    if (label != NULL) {
        strncpy(req.label, label, CA_TITLE_MAX - 1);
        req.label[CA_TITLE_MAX - 1] = '\0';
    }

    kern_return_t kr = mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0,
                                MACH_PORT_NULL, 2000, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS) {
        mach_port_destroy(mach_task_self(), reply);
        if (out_port_dead != NULL && kr != MACH_SEND_TIMED_OUT)
            *out_port_dead = 1;
        return -1;
    }

    union {
        ca_msg_desktop_ctrl_rep_t rep;
        unsigned char raw[256];
    } rbuf;
    memset(&rbuf, 0, sizeof(rbuf));
    kr = mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply, 10000,
                  MACH_PORT_NULL);
    mach_port_destroy(mach_task_self(), reply);
    if (kr != KERN_SUCCESS || rbuf.rep.header.msgh_id != CA_MSG_DESKTOP_CONTROL + 100)
        return -1;

    if (rbuf.rep.disp_width > 0 && rbuf.rep.disp_height > 0) {
        g_last_disp_w = rbuf.rep.disp_width;
        g_last_disp_h = rbuf.rep.disp_height;
    }
    if (out_rep != NULL)
        *out_rep = rbuf.rep;
    return rbuf.rep.status;
}

static int send_desktop_control(mach_port_t srv, uint32_t action, const char *label,
                                ca_msg_desktop_ctrl_rep_t *out_rep) {
    return send_desktop_control_ex(srv, action, label, out_rep, NULL);
}

/* A starting SkyLightServer answers before it knows the display size. Ask until
 * it does, so that the login window is not laid out for a default size. */
static void lw_wait_display_size(mach_port_t srv, ca_msg_desktop_ctrl_rep_t *rep) {
    const int64_t start_ms = lw_now_ms();
    const int64_t deadline_ms = start_ms + 60000;
    if (rep->disp_width > 0 && rep->disp_height > 0)
        return;
    useconds_t delay_us = 5000;
    while (!g_stop && lw_now_ms() < deadline_ms) {
        ca_msg_desktop_ctrl_rep_t q;
        int port_dead = 0;
        memset(&q, 0, sizeof(q));
        if (send_desktop_control_ex(srv, CA_DESKTOP_ACT_QUERY, "", &q, &port_dead) == 0 &&
            q.disp_width > 0 && q.disp_height > 0) {
            *rep = q;
            fprintf(stderr, "LOGINWINDOW: waited %lldms for the display size (%ux%u)\n",
                    (long long)(lw_now_ms() - start_ms), q.disp_width, q.disp_height);
            return;
        }
        if (port_dead)
            return; /* the caller's restart handling takes over */
        usleep(delay_us);
        if (delay_us < 25000)
            delay_us *= 2;
    }
}

/* Wait for SkyLightServer to finish display initialization (st == 0 and
 * non-zero disp_width x disp_height) before announcing session readiness or
 * launching Dock/SystemUIServer/Alacritty (P0-LIVE-8). */
static int lw_wait_desktop_session_ready(mach_port_t *carender_io,
                                         ca_msg_desktop_ctrl_rep_t *out_rep) {
    const int64_t start_ms = lw_now_ms();
    const int64_t deadline_ms = start_ms + 60000;
    int attempts = 0;
    int st = -1;
    ca_msg_desktop_ctrl_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    while (!g_stop) {
        if (*carender_io == MACH_PORT_NULL) {
            mach_port_t looked = MACH_PORT_NULL;
            if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &looked) ==
                    KERN_SUCCESS &&
                looked != MACH_PORT_NULL) {
                *carender_io = looked;
            }
        }

        int port_dead = 0;
        memset(&rep, 0, sizeof(rep));
        if (*carender_io != MACH_PORT_NULL) {
            st = send_desktop_control_ex(*carender_io, CA_DESKTOP_ACT_SESSION_READY, "Desktop",
                                         &rep, &port_dead);
        } else {
            st = -1;
        }
        attempts++;

        if (st == 0 && rep.disp_width > 0 && rep.disp_height > 0) {
            if (attempts > 1) {
                long long waited = (long long)(lw_now_ms() - start_ms);
                fprintf(stderr, "LOGINWINDOW: waited %lldms for SkyLight display ready (%ux%u)\n",
                        waited, rep.disp_width, rep.disp_height);
                LW_LOG_INFO("waited %lldms for SkyLight display ready (%ux%u)", waited,
                            rep.disp_width, rep.disp_height);
            }
            break;
        }

        if (port_dead && *carender_io != MACH_PORT_NULL) {
            mach_port_deallocate(mach_task_self(), *carender_io);
            *carender_io = MACH_PORT_NULL;
        }

        if (lw_now_ms() >= deadline_ms) {
            long long waited = (long long)(lw_now_ms() - start_ms);
            fprintf(stderr,
                    "LOGINWINDOW: timed out after %lldms waiting for SkyLight display ready "
                    "(st=%d disp=%ux%u)\n",
                    waited, st, rep.disp_width, rep.disp_height);
            LW_LOG_ERROR(
                "timed out after %lldms waiting for SkyLight display ready (st=%d disp=%ux%u)",
                waited, st, rep.disp_width, rep.disp_height);
            break;
        }
        usleep(attempts < 4 ? 5000 : (attempts < 10 ? 15000 : 25000));
    }

    if (out_rep != NULL)
        *out_rep = rep;
    return st;
}

static void *lw_server_watch_thread(void *arg) {
    (void)arg;
    for (;;) {
        union {
            mach_msg_header_t hdr;
            mach_dead_name_notification_t dn;
            unsigned char raw[128];
        } msg;
        memset(&msg, 0, sizeof(msg));
        kern_return_t kr = mach_msg(&msg.hdr, MACH_RCV_MSG, 0, sizeof(msg.raw), g_srv_notify_port,
                                    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        if (kr != KERN_SUCCESS) {
            if (g_stop)
                break;
            usleep(10000);
            continue;
        }
        if (msg.hdr.msgh_id != MACH_NOTIFY_DEAD_NAME)
            continue;
        mach_port_t dead = msg.dn.not_port;
        int64_t now = lw_now_ms();
        int hit = 0;
        pthread_mutex_lock(&g_srv_mu);
        if (dead == g_srv_watched && !g_srv_dead) {
            g_srv_dead = 1;
            g_srv_dead_ms = now;
            hit = 1;
        }
        pthread_mutex_unlock(&g_srv_mu);
        if (dead != MACH_PORT_NULL)
            mach_port_deallocate(mach_task_self(), dead);
        if (hit) {
            lw_server_publish_state(0);
            fprintf(stderr, "LOGINWINDOW: SkyLightServer port=%u died t_ms=%lld\n", dead,
                    (long long)now);
            LW_LOG_ERROR("SkyLightServer port died t_ms=%lld", (long long)now);
            lw_wake_main();
        }
    }
    return NULL;
}

static int lw_server_watch_attach(mach_port_t p) {
    if (p == MACH_PORT_NULL)
        return 0;
    pthread_mutex_lock(&g_srv_mu);
    if (!g_srv_watcher_started) {
        if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &g_srv_notify_port) !=
            KERN_SUCCESS) {
            pthread_mutex_unlock(&g_srv_mu);
            return 0;
        }
        pthread_t th;
        if (pthread_create(&th, NULL, lw_server_watch_thread, NULL) != 0) {
            mach_port_mod_refs(mach_task_self(), g_srv_notify_port, MACH_PORT_RIGHT_RECEIVE, -1);
            g_srv_notify_port = MACH_PORT_NULL;
            pthread_mutex_unlock(&g_srv_mu);
            return 0;
        }
        pthread_detach(th);
        g_srv_watcher_started = 1;
    }
    mach_port_t prev = MACH_PORT_NULL;
    kern_return_t kr =
        mach_port_request_notification(mach_task_self(), p, MACH_NOTIFY_DEAD_NAME, 0,
                                       g_srv_notify_port, MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
    if (prev != MACH_PORT_NULL)
        mach_port_deallocate(mach_task_self(), prev);
    g_srv_watched = p;
    if (kr != KERN_SUCCESS) {
        g_srv_dead = 1;
        g_srv_dead_ms = lw_now_ms();
    } else {
        g_srv_dead = 0;
    }
    pthread_mutex_unlock(&g_srv_mu);
    if (kr != KERN_SUCCESS)
        fprintf(stderr, "LOGINWINDOW: SkyLightServer watch port=%u failed kr=%d\n", p, (int)kr);
    return kr == KERN_SUCCESS;
}

static int lw_server_dead_pending(void) {
    int dead;
    pthread_mutex_lock(&g_srv_mu);
    dead = g_srv_dead;
    pthread_mutex_unlock(&g_srv_mu);
    return dead;
}

/* Recover the SkyLightServer after its Mach service port died.
 * mode: 0 = login screen, 1 = lock screen, 2 = active desktop session.
 * Returns 0 and updates *carender_io when the fresh server answered the first
 * contact (which is also what makes launchd start it). */
static int lw_server_recover(mach_port_t *carender_io, int mode) {
    int64_t dead_ms;
    pthread_mutex_lock(&g_srv_mu);
    dead_ms = g_srv_dead_ms;
    pthread_mutex_unlock(&g_srv_mu);
    int64_t now = lw_now_ms();
    if (dead_ms == 0 || dead_ms > now)
        dead_ms = now;
    int64_t uptime = 0;
    if (g_srv_last_ready_ms != 0 && dead_ms >= g_srv_last_ready_ms)
        uptime = dead_ms - g_srv_last_ready_ms;
    int64_t wait_ms;
    if (uptime >= 10000) {
        g_srv_backoff_ms = 0;
        wait_ms = 0;
    } else if (g_srv_backoff_ms <= 0) {
        g_srv_backoff_ms = 1000;
        wait_ms = g_srv_backoff_ms;
    } else {
        g_srv_backoff_ms *= 2;
        if (g_srv_backoff_ms > 30000)
            g_srv_backoff_ms = 30000;
        wait_ms = g_srv_backoff_ms;
    }
    fprintf(stderr,
            "LOGINWINDOW: SkyLightServer died t_ms=%lld uptime_ms=%lld wait_ms=%lld mode=%d\n",
            (long long)dead_ms, (long long)uptime, (long long)wait_ms, mode);
    if (wait_ms > 0)
        LW_LOG_ERROR("SkyLightServer died; waiting %lldms before recovery", (long long)wait_ms);
    else
        LW_LOG_INFO("SkyLightServer died after a healthy run; recovering immediately");
    /* Only a successful recovery arms the healthy-uptime reset again; repeated
     * starts that die before answering must keep doubling the backoff. */
    g_srv_last_ready_ms = 0;
    int64_t until = lw_now_ms() + wait_ms;
    while (!g_stop && wait_ms > 0) {
        int64_t left = until - lw_now_ms();
        if (left <= 0)
            break;
        if (left > 20)
            left = 20;
        usleep((useconds_t)(left * 1000));
    }
    if (g_stop)
        return -1;

    mach_port_t old = *carender_io;
    mach_port_t fresh = MACH_PORT_NULL;
    if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &fresh) != KERN_SUCCESS ||
        fresh == MACH_PORT_NULL) {
        fprintf(stderr, "LOGINWINDOW: SkyLightServer lookup failed t_ms=%lld\n",
                (long long)lw_now_ms());
        LW_LOG_ERROR("SkyLightServer lookup failed");
        pthread_mutex_lock(&g_srv_mu);
        g_srv_dead = 1;
        g_srv_dead_ms = lw_now_ms();
        pthread_mutex_unlock(&g_srv_mu);
        return -1;
    }
    /* Keep the old right until the new one has a different port name, so a
     * stale dead-name notification cannot match the new server port. */
    (void)lw_server_watch_attach(fresh);
    *carender_io = fresh;
    if (old != MACH_PORT_NULL && old != fresh)
        mach_port_deallocate(mach_task_self(), old);

    uint32_t action = (mode == 2) ? CA_DESKTOP_ACT_SESSION_READY : CA_DESKTOP_ACT_LOGIN_SCREEN;
    const char *label = (mode == 2) ? "Desktop" : (mode == 1 ? "Lock" : "Login");
    ca_msg_desktop_ctrl_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    int port_dead = 0;
    int64_t contact_ms = lw_now_ms();
    int st = send_desktop_control_ex(fresh, action, label, &rep, &port_dead);
    if (st != 0) {
        fprintf(stderr,
                "LOGINWINDOW: SkyLightServer recovery contact failed mode=%d action=%u st=%d "
                "port_dead=%d t_ms=%lld\n",
                mode, action, st, port_dead, (long long)lw_now_ms());
        LW_LOG_ERROR("SkyLightServer recovery contact failed mode=%d st=%d", mode, st);
        pthread_mutex_lock(&g_srv_mu);
        if (!g_srv_dead) {
            g_srv_dead = 1;
            g_srv_dead_ms = lw_now_ms();
        }
        pthread_mutex_unlock(&g_srv_mu);
        return -1;
    }
    if (g_srv_state_tok >= 0) {
        g_srv_state_gen++;
        lw_server_publish_state(g_srv_state_gen);
    }
    g_srv_last_ready_ms = lw_now_ms();
    fprintf(stderr,
            "LOGINWINDOW: SkyLightServer recovered mode=%d action=%u st=%d disp=%ux%u "
            "contact_ms=%lld t_ms=%lld\n",
            mode, action, st, rep.disp_width, rep.disp_height,
            (long long)(g_srv_last_ready_ms - contact_ms), (long long)g_srv_last_ready_ms);
    LW_LOG_INFO("SkyLightServer recovered mode=%d t_ms=%lld", mode, (long long)g_srv_last_ready_ms);
    return 0;
}

static int lw_win_set_surface(mach_port_t srv, uint32_t wid, IOSurfaceRef surf) {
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
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                 2000, MACH_PORT_NULL) == KERN_SUCCESS) {
        union {
            ca_msg_win_rep_t rep;
            unsigned char raw[128];
        } rbuf;
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply,
                     10000, MACH_PORT_NULL) == KERN_SUCCESS) {
            rc = rbuf.rep.status;
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    mach_port_deallocate(mach_task_self(), sport);
    return rc;
}

static void lw_win_set_level(mach_port_t srv, uint32_t wid, int32_t level, int is_opaque) {
    /* NOTE: SkyLightServer reads req.opaque for BOTH CA_WIN_ATTR_MENUBAR_EXTRA
     * and CA_WIN_ATTR_OPAQUE, so send them in two separate SET_ATTRS calls:
     * 1) Set window level and explicitly clear menubar_extra (opaque = 0)
     * 2) Set opaque flag (1 for Login Screen, 0 for frosted Lock Screen) */
    for (int pass = 0; pass < 2; pass++) {
        mach_port_t reply = MACH_PORT_NULL;
        if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
            return;
        ca_msg_win_set_attrs_req_t req;
        memset(&req, 0, sizeof(req));
        req.header.msgh_bits =
            MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
        req.header.msgh_size = sizeof(req);
        req.header.msgh_remote_port = srv;
        req.header.msgh_local_port = reply;
        req.header.msgh_id = CA_MSG_WIN_SET_ATTRS;
        req.wid = wid;
        if (pass == 0) {
            req.mask = CA_WIN_ATTR_LEVEL | CA_WIN_ATTR_MENUBAR_EXTRA;
            req.level = level;
            req.opaque = 0;
        } else {
            req.mask = CA_WIN_ATTR_OPAQUE;
            req.opaque = is_opaque ? 1 : 0;
        }
        if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                     2000, MACH_PORT_NULL) == KERN_SUCCESS) {
            union {
                ca_msg_win_rep_t rep;
                unsigned char raw[128];
            } rbuf;
            (void)mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf),
                           reply, 10000, MACH_PORT_NULL);
        }
        mach_port_destroy(mach_task_self(), reply);
    }
}

static void lw_win_flush_rect(mach_port_t srv, uint32_t wid, int x, int y, int w, int h) {
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return;
    ca_msg_win_flush_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = srv;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_FLUSH;
    req.wid = wid;
    req.dirty_x = x;
    req.dirty_y = y;
    req.dirty_w = w;
    req.dirty_h = h;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                 2000, MACH_PORT_NULL) == KERN_SUCCESS) {
        union {
            ca_msg_win_rep_t rep;
            unsigned char raw[128];
        } rbuf;
        (void)mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply,
                       10000, MACH_PORT_NULL);
    }
    mach_port_destroy(mach_task_self(), reply);
}

/* UI rendering is implemented in HarmonyLoginShell (HLSStyle*.c). */

/* ---- User lookup & /usr/libexec/eden-auth authentication ---- */

typedef struct lw_user_info {
    char username[64];
    char gecos[128];
    char home[128];
    char shell[64];
    uid_t uid;
    gid_t gid;
} lw_user_info_t;

static void lw_lookup_user(const char *username, lw_user_info_t *out) {
    memset(out, 0, sizeof(*out));
    strncpy(out->username, username ? username : "root", sizeof(out->username) - 1);
    strncpy(out->gecos, out->username, sizeof(out->gecos) - 1);
    if (strcmp(out->username, "root") == 0) {
        strncpy(out->home, "/var/root", sizeof(out->home) - 1);
        out->uid = 0;
        out->gid = 0;
    } else {
        snprintf(out->home, sizeof(out->home), "/Users/%s", out->username);
        out->uid = 501;
        out->gid = 20;
    }
    strncpy(out->shell, "/bin/zsh", sizeof(out->shell) - 1);

    /* Check /etc/eden-passwd first (authoritative local user DB) */
    FILE *f = fopen("/etc/eden-passwd", "r");
    if (f != NULL) {
        char line[512];
        size_t ulen = strlen(out->username);
        while (fgets(line, sizeof(line), f) != NULL) {
            if (line[0] == '#' || line[0] == '\n')
                continue;
            if (strncmp(line, out->username, ulen) == 0 && line[ulen] == ':') {
                /* Format: name:pw:uid:gid:class:change:expire:gecos:home:shell */
                char *fields[10] = {0};
                char *p = line;
                for (int i = 0; i < 10 && p; i++) {
                    fields[i] = p;
                    char *sep = strpbrk(p, ":\r\n");
                    if (sep) {
                        if (*sep == ':') {
                            *sep = '\0';
                            p = sep + 1;
                        } else {
                            *sep = '\0';
                            p = NULL;
                        }
                    } else {
                        p = NULL;
                    }
                }
                if (fields[2] && fields[2][0])
                    out->uid = (uid_t)strtoul(fields[2], NULL, 10);
                if (fields[3] && fields[3][0])
                    out->gid = (gid_t)strtoul(fields[3], NULL, 10);
                if (fields[7] && fields[7][0]) {
                    strncpy(out->gecos, fields[7], sizeof(out->gecos) - 1);
                    out->gecos[sizeof(out->gecos) - 1] = '\0';
                }
                if (fields[8] && fields[8][0]) {
                    /* Legacy dev /etc/eden-passwd entries may list /var/root for
                     * non-root users; prefer /Users/<username> unless root. */
                    if (out->uid == 0 || strcmp(fields[8], "/var/root") != 0) {
                        strncpy(out->home, fields[8], sizeof(out->home) - 1);
                        out->home[sizeof(out->home) - 1] = '\0';
                    }
                }
                if (fields[9] && fields[9][0]) {
                    strncpy(out->shell, fields[9], sizeof(out->shell) - 1);
                    out->shell[sizeof(out->shell) - 1] = '\0';
                }
                fclose(f);
                return;
            }
        }
        fclose(f);
    }

    struct passwd *pw = getpwnam(out->username);
    if (pw != NULL) {
        out->uid = pw->pw_uid;
        out->gid = pw->pw_gid;
        if (pw->pw_gecos && pw->pw_gecos[0]) {
            strncpy(out->gecos, pw->pw_gecos, sizeof(out->gecos) - 1);
            out->gecos[sizeof(out->gecos) - 1] = '\0';
        }
        if (pw->pw_dir && pw->pw_dir[0]) {
            strncpy(out->home, pw->pw_dir, sizeof(out->home) - 1);
            out->home[sizeof(out->home) - 1] = '\0';
        }
        if (pw->pw_shell && pw->pw_shell[0]) {
            strncpy(out->shell, pw->pw_shell, sizeof(out->shell) - 1);
            out->shell[sizeof(out->shell) - 1] = '\0';
        }
    }
}

static int lw_enumerate_login_users(const lw_user_info_t *primary, lw_user_info_t *out, int cap,
                                    int *out_selected) {
    int n = 0;
    if (out_selected)
        *out_selected = 0;
    if (cap <= 0 || !out)
        return 0;
    if (primary && primary->username[0]) {
        out[n++] = *primary;
    }

    FILE *f = fopen("/etc/eden-passwd", "r");
    if (f != NULL) {
        char line[512];
        while (n < cap && fgets(line, sizeof(line), f) != NULL) {
            if (line[0] == '#' || line[0] == '\n')
                continue;
            char *nl = strpbrk(line, "\r\n");
            if (nl)
                *nl = '\0';
            char *fields[4] = {0};
            char *p = line;
            for (int i = 0; i < 4 && p != NULL; i++) {
                fields[i] = p;
                char *colon = strchr(p, ':');
                if (colon) {
                    *colon = '\0';
                    p = colon + 1;
                } else {
                    p = NULL;
                }
            }
            if (!fields[0] || !fields[0][0] || !fields[2] || !fields[2][0])
                continue;
            if (fields[0][0] == '_' || strcmp(fields[0], "nobody") == 0)
                continue;
            unsigned long uid = strtoul(fields[2], NULL, 10);
            if (uid < 500)
                continue;
            int dup = 0;
            for (int i = 0; i < n; i++) {
                if (strcmp(out[i].username, fields[0]) == 0) {
                    dup = 1;
                    break;
                }
            }
            if (dup)
                continue;
            lw_lookup_user(fields[0], &out[n]);
            n++;
        }
        fclose(f);
    }
    return n;
}

static void lw_pick_login_user(lw_user_info_t *out) {
    char uname[64] = "root";
    FILE *fu = fopen("/etc/eden-login-user", "r");
    if (fu != NULL) {
        char buf[64];
        if (fgets(buf, sizeof(buf), fu) != NULL) {
            char *nl = strpbrk(buf, "\r\n \t");
            if (nl)
                *nl = '\0';
            if (buf[0] != '\0') {
                strncpy(uname, buf, sizeof(uname) - 1);
                uname[sizeof(uname) - 1] = '\0';
            }
        }
        fclose(fu);
    }
    lw_lookup_user(uname, out);
}

/* Authenticate strictly via /usr/libexec/eden-auth <user> (password on stdin pipe).
 * Fallback to /etc/master.passwd + crypt() ONLY if /usr/libexec/eden-auth is absent. */
static int lw_authenticate_user(const char *username, const char *password) {
    if (!username || !password)
        return 0;

    if (access(LW_EDEN_AUTH_BIN, X_OK) == 0) {
        int pfd[2];
        if (pipe(pfd) != 0)
            return 0;

        posix_spawn_file_actions_t fa;
        posix_spawn_file_actions_init(&fa);
        posix_spawn_file_actions_adddup2(&fa, pfd[0], STDIN_FILENO);
        posix_spawn_file_actions_addclose(&fa, pfd[0]);
        posix_spawn_file_actions_addclose(&fa, pfd[1]);
        posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
        posix_spawn_file_actions_addopen(&fa, STDERR_FILENO, "/dev/null", O_WRONLY, 0);

        char *argv[] = {(char *)LW_EDEN_AUTH_BIN, (char *)username, NULL};
        char *envp[] = {"PATH=/usr/sbin:/sbin:/usr/bin:/bin", NULL};
        pid_t pid = -1;
        int rc = posix_spawn(&pid, LW_EDEN_AUTH_BIN, &fa, NULL, argv, envp);
        posix_spawn_file_actions_destroy(&fa);
        close(pfd[0]);

        if (rc != 0 || pid <= 0) {
            close(pfd[1]);
            fprintf(stderr, "LOGINWINDOW: posix_spawn(%s) failed rc=%d\n", LW_EDEN_AUTH_BIN, rc);
            return 0;
        }

        size_t plen = strlen(password);
        if (plen > 0)
            (void)write(pfd[1], password, plen);
        (void)write(pfd[1], "\n", 1);
        close(pfd[1]);

        int status = 0;
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
        }
        if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
            return 1;
        return 0;
    }

    /* Fallback ONLY when /usr/libexec/eden-auth is absent */
    const char *db_paths[2] = {"/etc/master.passwd", "/etc/eden-passwd"};
    for (int d = 0; d < 2; d++) {
        FILE *f = fopen(db_paths[d], "r");
        if (f == NULL)
            continue;
        char line[512];
        size_t ulen = strlen(username);
        while (fgets(line, sizeof(line), f) != NULL) {
            if (line[0] == '#' || line[0] == '\n')
                continue;
            if (strncmp(line, username, ulen) == 0 && line[ulen] == ':') {
                char *p1 = line + ulen + 1;
                char *p2 = strpbrk(p1, ":\r\n");
                if (p2 != NULL)
                    *p2 = '\0';
                fclose(f);
                if (p1[0] == '\0')
                    return (password[0] == '\0') ? 1 : 0;
                if (strcmp(p1, "*") == 0 || strcmp(p1, "!") == 0)
                    return 0;
                char *c = crypt(password, p1);
                if (c != NULL && strcmp(c, p1) == 0)
                    return 1;
                return 0;
            }
        }
        fclose(f);
    }

    struct passwd *pw = getpwnam(username);
    if (pw == NULL)
        return 0;
    if (pw->pw_passwd == NULL || pw->pw_passwd[0] == '\0')
        return (password[0] == '\0') ? 1 : 0;
    if (strcmp(pw->pw_passwd, "*") == 0 || strcmp(pw->pw_passwd, "!") == 0)
        return 0;
    char *c = crypt(password, pw->pw_passwd);
    return (c != NULL && strcmp(c, pw->pw_passwd) == 0) ? 1 : 0;
}

static int lw_should_autologin(void) {
    if (access("/tmp/eden-force-login", F_OK) == 0 || access("/etc/eden-force-login", F_OK) == 0)
        return 0;
    if (access("/etc/eden-autologin", F_OK) == 0 || access("/tmp/eden-autologin", F_OK) == 0)
        return 1;
    char bootargs[512];
    size_t len = sizeof(bootargs) - 1;
    memset(bootargs, 0, sizeof(bootargs));
    if (sysctlbyname("kern.bootargs", bootargs, &len, NULL, 0) == 0) {
        if (strstr(bootargs, "eden_autologin=1") != NULL ||
            strstr(bootargs, "eden.autologin=1") != NULL)
            return 1;
    }
    return 0;
}

/* ---- Full-Bleed macOS Sonoma/Sequoia Login & Lock Screen UI ---- */

typedef struct lw_ui_state {
    mach_port_t carender;
    CGSConnectionID cid;
    CGSWindowID wid;
    IOSurfaceRef surf;
    hls_ctx_t *renderer;
    const HLSStyleOps *style;
    char style_name[32];
    char theme_id[64];
    int disp_w, disp_h;
    int phys_w, phys_h;
    int scale;
    int is_lock;
    lw_user_info_t user;
    lw_user_info_t users[HLS_MAX_USERS];
    hls_user_entry_t user_entries[HLS_MAX_USERS];
    int user_count;
    int selected_user;
    int show_password;
    int hover_user;
    char hostname[64];
    char password[64];
    size_t pass_len;
    char status_msg[96];
    int status_is_err;
    int shake_dx;
    int shift_down;
    int ctrl_down;
    int alt_down;
    int cmd_down;
    int64_t lock_guard_until_ms;
    int lock_q_seen_up;
    int cur_x, cur_y;
    double rel_carry_x, rel_carry_y;
    uint32_t prev_btn;
    uint64_t btn_senders[4];
    uint32_t btn_masks[4];
    int btn_sender_count;
    int pass_focused;
    int caret_visible;
    int hover_submit;
    int hover_sleep;
    int hover_restart;
    int hover_shutdown;
    hls_layout_t layout;
    char last_time_str[16];
    char last_date_str[48];
    lw_action_t result;
    CFRunLoopRef runloop;
} lw_ui_state_t;

static uint32_t lw_combine_buttons(lw_ui_state_t *ui, uint64_t sid, uint32_t mask) {
    int idx = -1;
    for (int i = 0; i < ui->btn_sender_count; i++) {
        if (ui->btn_senders[i] == sid) {
            idx = i;
            break;
        }
    }
    if (idx < 0) {
        if (ui->btn_sender_count < 4)
            idx = ui->btn_sender_count++;
        else
            idx = 0;
        ui->btn_senders[idx] = sid;
    }
    ui->btn_masks[idx] = mask;
    uint32_t combined = 0;
    for (int i = 0; i < ui->btn_sender_count; i++)
        combined |= ui->btn_masks[i];
    return combined;
}

static void lw_format_clock(char *tbuf, size_t tlen, char *dbuf, size_t dlen) {
    time_t now = time(NULL);
    struct tm lt;
    localtime_r(&now, &lt);
    strftime(tbuf, tlen, "%H:%M", &lt);
    strftime(dbuf, dlen, "%A, %-d %B", &lt);
}

static void lw_fill_render_params(lw_ui_state_t *ui, const char *tbuf, const char *dbuf,
                                  hls_frame_params_t *out) {
    memset(out, 0, sizeof(*out));
    out->disp_w = ui->disp_w;
    out->disp_h = ui->disp_h;
    out->scale = ui->scale;
    out->is_lock = ui->is_lock;
    out->display_name = ui->user.gecos[0] ? ui->user.gecos : ui->user.username;
    out->username = ui->user.username;
    out->hostname = ui->hostname;
    out->time_str = tbuf;
    out->date_str = dbuf;
    out->users = ui->user_entries;
    out->user_count = ui->user_count;
    out->selected_user = ui->selected_user;
    out->show_password = ui->show_password;
    out->hover_user = ui->hover_user;
    out->pass_len = ui->pass_len;
    out->pass_focused = ui->pass_focused;
    out->caret_visible = ui->caret_visible;
    out->shake_dx = ui->shake_dx;
    out->status_msg = ui->status_msg;
    out->status_is_err = ui->status_is_err;
    out->hover_submit = ui->hover_submit;
    out->hover_sleep = ui->hover_sleep;
    out->hover_restart = ui->hover_restart;
    out->hover_shutdown = ui->hover_shutdown;
    out->layout = ui->layout;
}

static void lw_compute_layout(lw_ui_state_t *ui) {
    hls_compute_layout(ui->style, ui->disp_w, ui->disp_h, ui->is_lock, ui->user_count, &ui->layout);
}

static int lw_ui_paint_region(lw_ui_state_t *ui, int rx0, int ry0, int rx1, int ry1) {
    if (!ui || !ui->surf || !ui->renderer)
        return 0;
    int W = ui->disp_w, H = ui->disp_h;
    if (rx0 < 0)
        rx0 = 0;
    if (ry0 < 0)
        ry0 = 0;
    if (rx1 > W)
        rx1 = W;
    if (ry1 > H)
        ry1 = H;
    if (rx1 <= rx0 || ry1 <= ry0)
        return 0;

    char tbuf[16], dbuf[48];
    lw_format_clock(tbuf, sizeof(tbuf), dbuf, sizeof(dbuf));
    strncpy(ui->last_time_str, tbuf, sizeof(ui->last_time_str) - 1);
    strncpy(ui->last_date_str, dbuf, sizeof(ui->last_date_str) - 1);

    hls_frame_params_t params;
    lw_fill_render_params(ui, tbuf, dbuf, &params);

    if (IOSurfaceLock(ui->surf, 0, NULL) != KERN_SUCCESS)
        return 0;
    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(ui->surf);
    size_t bpr = IOSurfaceGetBytesPerRow(ui->surf);
    int surf_w_px = ui->phys_w;
    int surf_h_px = ui->phys_h;

    hls_render_region(ui->renderer, base, bpr, surf_w_px, surf_h_px, &params, rx0, ry0, rx1, ry1);

    IOSurfaceUnlock(ui->surf, 0, NULL);
    return 1;
}

static void lw_ui_render_region(lw_ui_state_t *ui, int rx0, int ry0, int rx1, int ry1) {
    if (!lw_ui_paint_region(ui, rx0, ry0, rx1, ry1))
        return;
    if (ui->wid == 0)
        return;
    int W = ui->disp_w, H = ui->disp_h;
    if (rx0 < 0)
        rx0 = 0;
    if (ry0 < 0)
        ry0 = 0;
    if (rx1 > W)
        rx1 = W;
    if (ry1 > H)
        ry1 = H;
    /* Flush in physical framebuffer pixel coordinates matching SLSNewWindow. */
    int fx0 = hm_pt_to_px((double)rx0, (double)ui->scale);
    int fy0 = hm_pt_to_px((double)ry0, (double)ui->scale);
    int fx1 = hm_pt_to_px((double)rx1, (double)ui->scale);
    int fy1 = hm_pt_to_px((double)ry1, (double)ui->scale);
    if (fx1 > ui->phys_w)
        fx1 = ui->phys_w;
    if (fy1 > ui->phys_h)
        fy1 = ui->phys_h;
    lw_win_flush_rect(ui->carender, ui->wid, fx0, fy0, fx1 - fx0, fy1 - fy0);
}

static void lw_render_pill(lw_ui_state_t *ui) {
    int x0 = 0, y0 = 0, x1 = ui->disp_w, y1 = ui->disp_h;
    if (ui->style && ui->style->dirtyRectForInput) {
        ui->style->dirtyRectForInput(&ui->layout, &x0, &y0, &x1, &y1);
    }
    lw_ui_render_region(ui, x0, y0, x1, y1);
}

static void lw_play_shake_animation(lw_ui_state_t *ui) {
    /* Smooth horizontal damped spring-shake (~240ms across 10 frames) */
    static const int kShakeFrames[10] = {16, -14, 11, -9, 7, -5, 3, -2, 1, 0};
    for (int i = 0; i < 10; i++) {
        ui->shake_dx = kShakeFrames[i];
        lw_render_pill(ui);
        usleep(22000);
    }
    ui->shake_dx = 0;
}

static int lw_try_submit(lw_ui_state_t *ui) {
    ui->password[ui->pass_len] = '\0';
    if (lw_authenticate_user(ui->user.username, ui->password)) {
        if (ui->is_lock) {
            fprintf(stderr, "LOGINWINDOW: screen unlocked user=%s\n", ui->user.username);
            LW_LOG_INFO("screen unlocked user=%s", ui->user.username);
            snprintf(ui->status_msg, sizeof(ui->status_msg), "Unlocking...");
        } else {
            fprintf(stderr, "LOGINWINDOW: authenticated user=%s\n", ui->user.username);
            LW_LOG_INFO("authenticated user=%s", ui->user.username);
            snprintf(ui->status_msg, sizeof(ui->status_msg), "Signing in...");
        }
        ui->status_is_err = 0;
        lw_render_pill(ui);
        memset(ui->password, 0, sizeof(ui->password));
        ui->pass_len = 0;
        ui->result = LW_ACTION_AUTH_OK;
        if (ui->runloop)
            CFRunLoopStop(ui->runloop);
        return 1;
    }

    pthread_mutex_lock(&g_state_mu);
    g_auth_failures++;
    pthread_mutex_unlock(&g_state_mu);

    if (ui->is_lock) {
        fprintf(stderr, "LOGINWINDOW: auth failed (locked) for user=%s\n", ui->user.username);
        LW_LOG_ERROR("lock authentication failed for user=%s", ui->user.username);
    } else {
        fprintf(stderr, "LOGINWINDOW: auth failed for user=%s\n", ui->user.username);
        LW_LOG_ERROR("authentication failed for user=%s", ui->user.username);
    }
    memset(ui->password, 0, sizeof(ui->password));
    ui->pass_len = 0;
    ui->pass_focused = 1;
    ui->caret_visible = 1;
    snprintf(ui->status_msg, sizeof(ui->status_msg), "Incorrect password");
    ui->status_is_err = 1;
    lw_play_shake_animation(ui);
    return 0;
}

static char hid_usage_to_ascii(CFIndex usage, int shift) {
    if (usage >= 0x04 && usage <= 0x1D) {
        char c = (char)('a' + (usage - 0x04));
        return shift ? (char)(c - 'a' + 'A') : c;
    }
    if (usage >= 0x1E && usage <= 0x26) {
        static const char *sh = "!@#$%^&*(";
        return shift ? sh[usage - 0x1E] : (char)('1' + (usage - 0x1E));
    }
    if (usage == 0x27)
        return shift ? ')' : '0';
    if (usage == 0x2C)
        return ' ';
    if (usage == 0x2D)
        return shift ? '_' : '-';
    if (usage == 0x2E)
        return shift ? '+' : '=';
    if (usage == 0x2F)
        return shift ? '{' : '[';
    if (usage == 0x30)
        return shift ? '}' : ']';
    if (usage == 0x31)
        return shift ? '|' : '\\';
    if (usage == 0x33)
        return shift ? ':' : ';';
    if (usage == 0x34)
        return shift ? '"' : '\'';
    if (usage == 0x35)
        return shift ? '~' : '`';
    if (usage == 0x36)
        return shift ? '<' : ',';
    if (usage == 0x37)
        return shift ? '>' : '.';
    if (usage == 0x38)
        return shift ? '?' : '/';
    return 0;
}

static int lw_in_rect(int x, int y, hls_rect_t r) {
    return (r.w > 0 && r.h > 0 && x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h);
}

static void lw_ui_hid_cb(void *target, void *refcon, void *sender, IOHIDEventRef event) {
    (void)target;
    (void)sender;
    lw_ui_state_t *ui = (lw_ui_state_t *)refcon;
    if (!ui || !event || ui->result != LW_ACTION_NONE)
        return;

    IOHIDEventType type = IOHIDEventGetType(event);
    if (type == kIOHIDEventTypeKeyboard) {
        CFIndex usage = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardUsage);
        CFIndex down = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardDown);
        if (usage == 0xE1 || usage == 0xE5) {
            ui->shift_down = down ? 1 : 0;
            return;
        }
        if (usage == 0xE0 || usage == 0xE4) {
            ui->ctrl_down = down ? 1 : 0;
            return;
        }
        if (usage == 0xE2 || usage == 0xE6) {
            ui->alt_down = down ? 1 : 0;
            return;
        }
        if (usage == 0xE3 || usage == 0xE7) {
            ui->cmd_down = down ? 1 : 0;
            return;
        }
        if (usage == 0x14 && !down) {
            ui->lock_q_seen_up = 1;
        }
        if (!down)
            return;
        /* Ignore Ctrl+Cmd+Q repeat / chorded shortcut keys so they never leak
         * into the password buffer (P0-LIVE-14). */
        if (ui->is_lock && usage == 0x14 && !ui->lock_q_seen_up &&
            lw_now_ms() < ui->lock_guard_until_ms) {
            return;
        }
        if (!ui->show_password) {
            if (usage == 0x52 || usage == 0x51) { /* Up / Down arrows cycle user switcher */
                if (ui->user_count > 1) {
                    if (usage == 0x52) {
                        ui->selected_user =
                            (ui->selected_user + ui->user_count - 1) % ui->user_count;
                    } else {
                        ui->selected_user = (ui->selected_user + 1) % ui->user_count;
                    }
                    ui->user = ui->users[ui->selected_user];
                    lw_render_pill(ui);
                }
                return;
            }
            if (usage == 0x28 || usage == 0x58) { /* Return / Keypad Enter opens password prompt */
                ui->show_password = 1;
                ui->pass_focused = 1;
                ui->caret_visible = 1;
                ui->hover_user = -1;
                lw_render_pill(ui);
                return;
            }
            if (ui->ctrl_down || ui->cmd_down || ui->alt_down)
                return;
            char ch = hid_usage_to_ascii(usage, ui->shift_down);
            if (ch != 0 && ui->pass_len + 1 < sizeof(ui->password)) {
                ui->show_password = 1;
                ui->pass_focused = 1;
                ui->caret_visible = 1;
                ui->hover_user = -1;
                ui->password[ui->pass_len++] = ch;
                ui->password[ui->pass_len] = '\0';
                ui->status_msg[0] = '\0';
                lw_render_pill(ui);
            }
            return;
        }
        if (usage == 0x28 || usage == 0x58) { /* Return / Keypad Enter */
            lw_try_submit(ui);
            return;
        }
        if (usage == 0x29 ||
            (usage == 0x2A && ui->cmd_down)) { /* Escape or Cmd+Backspace clears input */
            if (usage == 0x29 && ui->pass_len == 0 && !ui->is_lock &&
                strcmp(ui->style_name, "modern") == 0 && ui->user_count > 1) {
                ui->show_password = 0;
                ui->status_msg[0] = '\0';
                ui->hover_submit = 0;
                lw_render_pill(ui);
                return;
            }
            memset(ui->password, 0, sizeof(ui->password));
            ui->pass_len = 0;
            ui->status_msg[0] = '\0';
            lw_render_pill(ui);
            return;
        }
        if (ui->ctrl_down || ui->cmd_down || ui->alt_down) {
            return;
        }
        if (!ui->pass_focused) {
            ui->pass_focused = 1;
            ui->caret_visible = 1;
        }
        if (usage == 0x2A) { /* Backspace */
            if (ui->pass_len > 0) {
                ui->pass_len--;
                ui->password[ui->pass_len] = '\0';
                ui->status_msg[0] = '\0';
                ui->caret_visible = 1;
                lw_render_pill(ui);
            }
            return;
        }
        char ch = hid_usage_to_ascii(usage, ui->shift_down);
        if (ch != 0 && ui->pass_len + 1 < sizeof(ui->password)) {
            ui->password[ui->pass_len++] = ch;
            ui->password[ui->pass_len] = '\0';
            ui->status_msg[0] = '\0';
            ui->caret_visible = 1;
            lw_render_pill(ui);
        }
    } else if (type == kIOHIDEventTypePointer) {
        double rx = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldPointerX);
        double ry = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldPointerY);
        uint32_t btn =
            (uint32_t)IOHIDEventGetIntegerValue(event, kIOHIDEventFieldPointerButtonMask);
        uint64_t sid = IOHIDEventGetSenderID(event);
        /* A mouse delta such as (1,0) also lies within 0..1, so only the flag can tell. */
        int absolute = (IOHIDEventGetEventFlags(event) & kIOHIDEventOptionIsAbsolute) != 0;
        if (absolute && (rx != 0.0 || ry != 0.0)) {
            int max_x = (ui->disp_w > 1) ? (ui->disp_w - 1) : 0;
            int max_y = (ui->disp_h > 1) ? (ui->disp_h - 1) : 0;
            ui->cur_x = (int)llround(rx * (double)max_x);
            ui->cur_y = (int)llround(ry * (double)max_y);
            ui->rel_carry_x = 0.0;
            ui->rel_carry_y = 0.0;
            if (ui->cur_x < 0)
                ui->cur_x = 0;
            if (ui->cur_y < 0)
                ui->cur_y = 0;
            if (ui->cur_x > max_x)
                ui->cur_x = max_x;
            if (ui->cur_y > max_y)
                ui->cur_y = max_y;
        } else if (rx != 0.0 || ry != 0.0) {
            /* Carry the fraction: at 2x a slow mouse moves half a point per event. */
            double sc = hm_clamp_scale((double)ui->scale);
            ui->rel_carry_x += hm_px_to_pt(rx, sc);
            ui->rel_carry_y += hm_px_to_pt(ry, sc);
            int dx = (int)trunc(ui->rel_carry_x);
            int dy = (int)trunc(ui->rel_carry_y);
            ui->cur_x += dx;
            ui->cur_y += dy;
            ui->rel_carry_x -= (double)dx;
            ui->rel_carry_y -= (double)dy;
            if (ui->cur_x < 0) {
                ui->cur_x = 0;
                ui->rel_carry_x = 0.0;
            }
            if (ui->cur_y < 0) {
                ui->cur_y = 0;
                ui->rel_carry_y = 0.0;
            }
            if (ui->cur_x >= ui->disp_w) {
                ui->cur_x = ui->disp_w - 1;
                ui->rel_carry_x = 0.0;
            }
            if (ui->cur_y >= ui->disp_h) {
                ui->cur_y = ui->disp_h - 1;
                ui->rel_carry_y = 0.0;
            }
        }
        uint32_t combined = lw_combine_buttons(ui, sid, btn);
        int left_down = (combined & 1u) && !(ui->prev_btn & 1u);
        ui->prev_btn = combined;

        if (left_down) {
            ca_msg_desktop_ctrl_rep_t qrep;
            memset(&qrep, 0, sizeof(qrep));
            if (send_desktop_control(ui->carender, CA_DESKTOP_ACT_QUERY, "", &qrep) == 0) {
                double sc = hm_clamp_scale((double)ui->scale);
                ui->cur_x = (int)llround(hm_px_to_pt((double)qrep.cursor_x, sc));
                ui->cur_y = (int)llround(hm_px_to_pt((double)qrep.cursor_y, sc));
                if (ui->cur_x < 0)
                    ui->cur_x = 0;
                if (ui->cur_y < 0)
                    ui->cur_y = 0;
                if (ui->cur_x >= ui->disp_w)
                    ui->cur_x = ui->disp_w - 1;
                if (ui->cur_y >= ui->disp_h)
                    ui->cur_y = ui->disp_h - 1;
                ui->rel_carry_x = 0.0;
                ui->rel_carry_y = 0.0;
            }
        }

        if (!ui->show_password) {
            int h_user = -1;
            int row_cnt = ui->layout.user_row_count;
            if (row_cnt > ui->user_count)
                row_cnt = ui->user_count;
            for (int i = 0; i < row_cnt; i++) {
                if (lw_in_rect(ui->cur_x, ui->cur_y, ui->layout.r_user_rows[i])) {
                    h_user = i;
                    break;
                }
            }
            if (h_user != ui->hover_user) {
                ui->hover_user = h_user;
                lw_render_pill(ui);
            }
            if (left_down && h_user >= 0 && h_user < ui->user_count) {
                ui->selected_user = h_user;
                ui->user = ui->users[h_user];
                ui->show_password = 1;
                ui->pass_focused = 1;
                ui->caret_visible = 1;
                ui->hover_user = -1;
                memset(ui->password, 0, sizeof(ui->password));
                ui->pass_len = 0;
                ui->status_msg[0] = '\0';
                lw_render_pill(ui);
            }
            return;
        }

        int h_sub = lw_in_rect(ui->cur_x, ui->cur_y, ui->layout.r_submit);
        int h_slp = !ui->is_lock && lw_in_rect(ui->cur_x, ui->cur_y, ui->layout.r_sleep);
        int h_rst = !ui->is_lock && lw_in_rect(ui->cur_x, ui->cur_y, ui->layout.r_restart);
        int h_shd = !ui->is_lock && lw_in_rect(ui->cur_x, ui->cur_y, ui->layout.r_shutdown);

        if (h_sub != ui->hover_submit) {
            ui->hover_submit = h_sub;
            lw_render_pill(ui);
        }
        if (h_slp != ui->hover_sleep || h_rst != ui->hover_restart || h_shd != ui->hover_shutdown) {
            ui->hover_sleep = h_slp;
            ui->hover_restart = h_rst;
            ui->hover_shutdown = h_shd;
            int px0 = 0, py0 = 0, px1 = ui->disp_w, py1 = ui->disp_h;
            if (ui->style && ui->style->dirtyRectForPowerBar) {
                ui->style->dirtyRectForPowerBar(&ui->layout, ui->disp_w, ui->disp_h, &px0, &py0,
                                                &px1, &py1);
            }
            lw_ui_render_region(ui, px0, py0, px1, py1);
        }

        if (left_down) {
            if (h_sub) {
                lw_try_submit(ui);
            } else if (!ui->is_lock && strcmp(ui->style_name, "modern") == 0 &&
                       ui->user_count > 1 &&
                       lw_in_rect(ui->cur_x, ui->cur_y, ui->layout.r_avatar)) {
                ui->show_password = 0;
                memset(ui->password, 0, sizeof(ui->password));
                ui->pass_len = 0;
                ui->status_msg[0] = '\0';
                ui->hover_submit = 0;
                lw_render_pill(ui);
            } else if (lw_in_rect(ui->cur_x, ui->cur_y, ui->layout.r_pass)) {
                ui->pass_focused = 1;
                ui->caret_visible = 1;
                lw_render_pill(ui);
            } else if (h_slp) {
                snprintf(ui->status_msg, sizeof(ui->status_msg), "Display sleep unavailable");
                ui->status_is_err = 0;
                lw_render_pill(ui);
            } else if (h_rst) {
                ui->result = LW_ACTION_RESTART;
                if (ui->runloop)
                    CFRunLoopStop(ui->runloop);
            } else if (h_shd) {
                ui->result = LW_ACTION_SHUTDOWN;
                if (ui->runloop)
                    CFRunLoopStop(ui->runloop);
            }
        }
    }
}

static void lw_process_ui_commands(lw_ui_state_t *ui) {
    lw_cmd_req_t *req;
    while ((req = lw_cmd_pop()) != NULL) {
        if (req->type == LW_CMD_AUTH) {
            strncpy(ui->password, req->arg, sizeof(ui->password) - 1);
            ui->password[sizeof(ui->password) - 1] = '\0';
            ui->pass_len = strlen(ui->password);
            int ok = lw_try_submit(ui);
            if (ok) {
                char msg[128];
                snprintf(msg, sizeof(msg), "OK authenticated user=%s\n", ui->user.username);
                lw_cmd_complete(req, msg);
            } else {
                lw_cmd_complete(req, "ERR auth_failed\n");
            }
        } else if (req->type == LW_CMD_LOCK) {
            if (ui->is_lock) {
                lw_cmd_complete(req, "OK already_locked\n");
            } else {
                lw_cmd_complete(req, "ERR not_in_session\n");
            }
        } else if (req->type == LW_CMD_LOGOUT) {
            if (ui->is_lock) {
                ui->result = LW_ACTION_LOGOUT;
                lw_cmd_complete(req, "OK logging_out\n");
                if (ui->runloop)
                    CFRunLoopStop(ui->runloop);
            } else {
                lw_cmd_complete(req, "OK already_logged_out\n");
            }
        } else if (req->type == LW_CMD_RESTART) {
            ui->result = LW_ACTION_RESTART;
            lw_cmd_complete(req, "OK restarting\n");
            if (ui->runloop)
                CFRunLoopStop(ui->runloop);
        } else if (req->type == LW_CMD_SHUTDOWN) {
            ui->result = LW_ACTION_SHUTDOWN;
            lw_cmd_complete(req, "OK shutting_down\n");
            if (ui->runloop)
                CFRunLoopStop(ui->runloop);
        } else {
            lw_cmd_complete(req, "ERR unsupported\n");
        }
        if (ui->result != LW_ACTION_NONE)
            break;
    }
}

/* P2-LIVE-78: Cache the baked lock-screen renderer and backing IOSurface
 * across lock/unlock cycles so repeat locks avoid re-allocating and re-baking
 * the 2560x1600 static backdrop from scratch. */
typedef struct {
    hls_ctx_t *renderer;
    IOSurfaceRef surf;
    int disp_w;
    int disp_h;
    int phys_w;
    int phys_h;
    int scale;
    char username[64];
    char hostname[64];
    char style_name[32];
} lw_lock_cache_t;

static lw_lock_cache_t g_lock_cache = {0};

static void lw_lock_cache_reset(void) {
    if (g_lock_cache.surf) {
        CFRelease(g_lock_cache.surf);
        g_lock_cache.surf = NULL;
    }
    if (g_lock_cache.renderer) {
        hls_destroy(g_lock_cache.renderer);
        g_lock_cache.renderer = NULL;
    }
    memset(&g_lock_cache, 0, sizeof(g_lock_cache));
}

static int lw_ui_create_window(lw_ui_state_t *ui, mach_port_t carender) {
    ui->carender = carender;
    ui->wid = 0;
    ui->cid = SLSMainConnectionID();
    CGRect localR = CGRectMake(0, 0, ui->phys_w, ui->phys_h);
    CGSRegionRef rgn = NULL;
    if (ui->cid == 0 || SLSNewRegionWithRect(&localR, &rgn) != kSLSErrorSuccess || !rgn) {
        fprintf(stderr, "LOGINWINDOW: failed to create SkyLight region\n");
        return -1;
    }
    CGSWindowID wid = 0;
    if (SLSNewWindow(ui->cid, 2, 0.0f, 0.0f, rgn, &wid) != kSLSErrorSuccess || wid == 0) {
        SLSReleaseRegion(rgn);
        fprintf(stderr, "LOGINWINDOW: failed to create SkyLight window\n");
        return -1;
    }
    SLSReleaseRegion(rgn);
    ui->wid = wid;
    if (lw_win_set_surface(carender, wid, ui->surf) != 0) {
        fprintf(stderr, "LOGINWINDOW: failed to attach IOSurface after restart\n");
        SLSReleaseWindow(ui->cid, wid);
        ui->wid = 0;
        return -1;
    }
    lw_win_set_level(carender, wid, ui->is_lock ? LW_SHIELDING_LEVEL : LW_LOGIN_LEVEL, 1);
    (void)SLSWindowSetBackdropMaterial(ui->cid, wid, SLBackdropMaterialNone,
                                       SLBackdropAppearanceDark, 0.0f, 0.0f, 0.0f);
    SLSOrderWindow(ui->cid, wid, kCGSOrderAbove, 0);
    lw_win_flush_rect(carender, wid, 0, 0, ui->phys_w, ui->phys_h);
    return 0;
}

static lw_action_t lw_run_auth_screen(mach_port_t *carender_io, int is_lock,
                                      lw_user_info_t *user_inout) {
    mach_port_t carender = *carender_io;
    ca_msg_desktop_ctrl_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    send_desktop_control(carender, CA_DESKTOP_ACT_LOGIN_SCREEN, is_lock ? "Lock" : "Login", &rep);
    lw_wait_display_size(carender, &rep);

    /* CARenderServer returns physical framebuffer pixels (e.g. 2560x1600 at 2x).
     * Convert to logical points via HarmonyMetrics so layout & CoreText CTM
     * scale 1:1 onto the physical IOSurface without double-scaling (P1-LIVE-1). */
    int phys_w = rep.disp_width ? (int)rep.disp_width
                                : (g_last_disp_w ? (int)g_last_disp_w : (int)CA_DEFAULT_DISP_WIDTH);
    int phys_h = rep.disp_height
                     ? (int)rep.disp_height
                     : (g_last_disp_h ? (int)g_last_disp_h : (int)CA_DEFAULT_DISP_HEIGHT);

    double backing_scale = 1.0;
    (void)SLSGetDisplayBackingScaleFactor(0, &backing_scale);
    double clamped_scale = hm_clamp_scale(backing_scale);
    int scale_i = (clamped_scale >= 1.5) ? 2 : 1;
    int dw = (int)llround(hm_px_to_pt((double)phys_w, (double)scale_i));
    int dh = (int)llround(hm_px_to_pt((double)phys_h, (double)scale_i));
    phys_w = hm_pt_to_px((double)dw, (double)scale_i);
    phys_h = hm_pt_to_px((double)dh, (double)scale_i);

    lw_ui_state_t ui;
    memset(&ui, 0, sizeof(ui));
    ui.carender = carender;
    ui.disp_w = dw;
    ui.disp_h = dh;
    ui.phys_w = phys_w;
    ui.phys_h = phys_h;
    ui.scale = scale_i;
    ui.is_lock = is_lock;
    if (rep.disp_width > 0 && rep.disp_height > 0) {
        ui.cur_x = (int)llround(hm_px_to_pt((double)rep.cursor_x, (double)scale_i));
        ui.cur_y = (int)llround(hm_px_to_pt((double)rep.cursor_y, (double)scale_i));
        if (ui.cur_x < 0)
            ui.cur_x = 0;
        if (ui.cur_y < 0)
            ui.cur_y = 0;
        if (ui.cur_x >= dw)
            ui.cur_x = dw - 1;
        if (ui.cur_y >= dh)
            ui.cur_y = dh - 1;
    } else {
        ui.cur_x = dw / 2;
        ui.cur_y = dh / 2;
    }
    ui.pass_focused = 1;
    ui.caret_visible = 1;
    if (is_lock) {
        ui.lock_guard_until_ms = lw_now_ms() + 350;
        ui.lock_q_seen_up = 0;
    }
    ui.user = *user_inout;
    ui.hover_user = -1;
    ui.user_count = lw_enumerate_login_users(&ui.user, ui.users, HLS_MAX_USERS, &ui.selected_user);
    for (int i = 0; i < ui.user_count; i++) {
        ui.user_entries[i].username = ui.users[i].username;
        ui.user_entries[i].display_name =
            ui.users[i].gecos[0] ? ui.users[i].gecos : ui.users[i].username;
    }
    if (gethostname(ui.hostname, sizeof(ui.hostname) - 1) != 0 || ui.hostname[0] == '\0' ||
        strcmp(ui.hostname, "localhost") == 0) {
        strncpy(ui.hostname, "Eden", sizeof(ui.hostname) - 1);
    } else {
        char *dot = strchr(ui.hostname, '.');
        if (dot)
            *dot = '\0';
    }

    ui.cid = SLSMainConnectionID();
    ui.style = HLSResolveStyleForUser(ui.cid, ui.user.username, ui.theme_id, sizeof(ui.theme_id),
                                      ui.style_name, sizeof(ui.style_name));
    if (!is_lock && strcmp(ui.style_name, "modern") == 0 && ui.user_count > 1) {
        ui.show_password = 0;
    } else {
        ui.show_password = 1;
    }
    lw_compute_layout(&ui);
    int use_lock_cache = 0;
    if (is_lock && g_lock_cache.renderer && g_lock_cache.surf && g_lock_cache.disp_w == dw &&
        g_lock_cache.disp_h == dh && g_lock_cache.phys_w == phys_w &&
        g_lock_cache.phys_h == phys_h && g_lock_cache.scale == scale_i &&
        strcmp(g_lock_cache.username, ui.user.username) == 0 &&
        strcmp(g_lock_cache.hostname, ui.hostname) == 0 &&
        strcmp(g_lock_cache.style_name, ui.style_name) == 0) {
        ui.renderer = g_lock_cache.renderer;
        ui.surf = g_lock_cache.surf;
        use_lock_cache = 1;
    } else {
        if (is_lock)
            lw_lock_cache_reset();
        ui.renderer = hls_create(dw, dh, scale_i, is_lock, ui.style);
        if (!ui.renderer) {
            fprintf(stderr, "LOGINWINDOW: failed to create renderer (%dx%d @%dx)\n", dw, dh,
                    scale_i);
            return LW_ACTION_NONE;
        }
        char tbuf[16], dbuf[48];
        lw_format_clock(tbuf, sizeof(tbuf), dbuf, sizeof(dbuf));
        hls_frame_params_t params;
        lw_fill_render_params(&ui, tbuf, dbuf, &params);
        hls_bake_static(ui.renderer, &params);
    }

    CGRect localR = CGRectMake(0, 0, phys_w, phys_h);
    CGSRegionRef rgn = NULL;
    if (ui.cid == 0 || SLSNewRegionWithRect(&localR, &rgn) != kSLSErrorSuccess || !rgn) {
        if (!use_lock_cache)
            hls_destroy(ui.renderer);
        fprintf(stderr, "LOGINWINDOW: failed to create SkyLight region\n");
        return LW_ACTION_NONE;
    }
    if (SLSNewWindow(ui.cid, 2, 0.0f, 0.0f, rgn, &ui.wid) != kSLSErrorSuccess || ui.wid == 0) {
        SLSReleaseRegion(rgn);
        if (!use_lock_cache)
            hls_destroy(ui.renderer);
        fprintf(stderr, "LOGINWINDOW: failed to create SkyLight window\n");
        return LW_ACTION_NONE;
    }
    SLSReleaseRegion(rgn);

    if (!use_lock_cache) {
        int w = phys_w, h = phys_h, bpe = 4, bpr = w * bpe;
        int pf = (int)0x42475241; /* 'BGRA' */
        CFMutableDictionaryRef props =
            CFDictionaryCreateMutable(kCFAllocatorDefault, 5, &kCFTypeDictionaryKeyCallBacks,
                                      &kCFTypeDictionaryValueCallBacks);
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
        CFRelease(nW);
        CFRelease(nH);
        CFRelease(nBPE);
        CFRelease(nBPR);
        CFRelease(nPF);
        CFRelease(props);

        if (!ui.surf) {
            fprintf(stderr, "LOGINWINDOW: failed to create IOSurface\n");
            SLSReleaseWindow(ui.cid, ui.wid);
            hls_destroy(ui.renderer);
            return LW_ACTION_NONE;
        }
    }

    /* Paint the complete initial frame (including active password caret) into
     * ui.surf BEFORE attaching/ordering the window onscreen so the very first
     * composited frame is crisp and complete with zero blank flash (P2-LIVE-21). */
    (void)lw_ui_paint_region(&ui, 0, 0, ui.disp_w, ui.disp_h);

    if (lw_win_set_surface(carender, ui.wid, ui.surf) != 0) {
        fprintf(stderr, "LOGINWINDOW: failed to attach IOSurface\n");
        if (!use_lock_cache) {
            CFRelease(ui.surf);
            hls_destroy(ui.renderer);
        }
        SLSReleaseWindow(ui.cid, ui.wid);
        return LW_ACTION_NONE;
    }

    if (is_lock && !use_lock_cache) {
        g_lock_cache.renderer = ui.renderer;
        g_lock_cache.surf = ui.surf;
        g_lock_cache.disp_w = dw;
        g_lock_cache.disp_h = dh;
        g_lock_cache.phys_w = phys_w;
        g_lock_cache.phys_h = phys_h;
        g_lock_cache.scale = scale_i;
        strncpy(g_lock_cache.username, ui.user.username, sizeof(g_lock_cache.username) - 1);
        strncpy(g_lock_cache.hostname, ui.hostname, sizeof(g_lock_cache.hostname) - 1);
        strncpy(g_lock_cache.style_name, ui.style_name, sizeof(g_lock_cache.style_name) - 1);
        use_lock_cache = 1;
    }

    /* Both Login Screen and Lock Screen are opaque full-display shielding
     * surfaces so underlying desktop content cannot bleed through (P0-LIVE-6). */
    lw_win_set_level(carender, ui.wid, is_lock ? LW_SHIELDING_LEVEL : LW_LOGIN_LEVEL, 1);
    (void)SLSWindowSetBackdropMaterial(ui.cid, ui.wid, SLBackdropMaterialNone,
                                       SLBackdropAppearanceDark, 0.0f, 0.0f, 0.0f);
    SLSOrderWindow(ui.cid, ui.wid, kCGSOrderAbove, 0);
    lw_win_flush_rect(ui.carender, ui.wid, 0, 0, ui.phys_w, ui.phys_h);

    if (is_lock) {
        lw_set_state(LW_STATE_LOCKED);
        fprintf(stderr,
                "LOGINWINDOW: lock screen active user=%s style=%s theme=%s level=%d rect=(0,0 "
                "%dx%d @%dx)\n",
                ui.user.username, ui.style_name, ui.theme_id, LW_SHIELDING_LEVEL, dw, dh, scale_i);
        LW_LOG_INFO("lock screen active user=%s style=%s theme=%s", ui.user.username, ui.style_name,
                    ui.theme_id);
    } else {
        lw_set_state(LW_STATE_LOGIN);
        FILE *fm = fopen("/tmp/loginwindow.ui", "w");
        if (fm) {
            fprintf(fm,
                    "login_ui=1 user=%s style=%s theme=%s x=0 y=0 w=%d h=%d btn_x=%d btn_y=%d\n",
                    ui.user.username, ui.style_name, ui.theme_id, dw, dh,
                    ui.layout.r_submit.x + ui.layout.r_submit.w / 2,
                    ui.layout.r_submit.y + ui.layout.r_submit.h / 2);
            fclose(fm);
        }
        fprintf(stderr,
                "LOGINWINDOW: login screen ready user=%s style=%s theme=%s rect=(0,0 %dx%d @%dx) "
                "btn=(%d,%d)\n",
                ui.user.username, ui.style_name, ui.theme_id, dw, dh, scale_i,
                ui.layout.r_submit.x + ui.layout.r_submit.w / 2,
                ui.layout.r_submit.y + ui.layout.r_submit.h / 2);
        LW_LOG_INFO("login screen ready user=%s style=%s theme=%s", ui.user.username, ui.style_name,
                    ui.theme_id);
    }

    IOHIDEventSystemClientRef hid = NULL;
    for (int i = 0; i < 20 && hid == NULL && !g_stop; i++) {
        hid = IOHIDEventSystemClientCreateWithType(kCFAllocatorDefault,
                                                   kIOHIDEventSystemClientTypeMonitor, NULL);
        if (!hid)
            usleep(50000);
    }
    ui.runloop = CFRunLoopGetCurrent();
    g_active_runloop = ui.runloop;
    if (hid != NULL) {
        IOHIDEventSystemClientRegisterEventCallback(hid, lw_ui_hid_cb, NULL, &ui);
        IOHIDEventSystemClientScheduleWithRunLoop(hid, ui.runloop, kCFRunLoopDefaultMode);
    }

    int64_t last_blink_ms = lw_now_ms();
    int64_t last_clock_ms = last_blink_ms;
    int need_rebuild = 0;

    while (ui.result == LW_ACTION_NONE && !g_stop) {
        lw_drain_wake_pipe();
        if (lw_server_dead_pending()) {
            if (lw_server_recover(carender_io, is_lock ? 1 : 0) != 0)
                continue;
            carender = *carender_io;
            ui.carender = carender;
            ui.wid = 0;
            need_rebuild = 1;
        }
        if (need_rebuild) {
            (void)lw_ui_paint_region(&ui, 0, 0, ui.disp_w, ui.disp_h);
            int rebuilt = lw_ui_create_window(&ui, carender) == 0;
            if (!rebuilt) {
                fprintf(stderr, "LOGINWINDOW: retrying %s window rebuild after restart\n",
                        is_lock ? "lock" : "login");
                usleep(20000);
                continue;
            }
            need_rebuild = 0;
            last_blink_ms = lw_now_ms();
            last_clock_ms = last_blink_ms;
            if (is_lock) {
                fprintf(stderr,
                        "LOGINWINDOW: lock screen restored after SkyLightServer restart user=%s "
                        "level=%d rect=(0,0 %dx%d @%dx)\n",
                        ui.user.username, LW_SHIELDING_LEVEL, dw, dh, scale_i);
                LW_LOG_INFO("lock screen restored after SkyLightServer restart");
            } else {
                fprintf(stderr,
                        "LOGINWINDOW: login screen restored after SkyLightServer restart user=%s\n",
                        ui.user.username);
                LW_LOG_INFO("login screen restored after SkyLightServer restart");
            }
        }
        lw_process_ui_commands(&ui);
        if (ui.result != LW_ACTION_NONE || g_stop)
            break;

        if (is_lock && g_sig_logout) {
            g_sig_logout = 0;
            ui.result = LW_ACTION_LOGOUT;
            break;
        }
        if (g_sig_lock) {
            g_sig_lock = 0;
        }
        lw_drain_lock_notify();

        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, true);

        if (ui.result != LW_ACTION_NONE || g_stop)
            break;

        /* Reap any exited children during lock screen without respawning */
        if (is_lock) {
            int st = 0;
            while (waitpid(-1, &st, WNOHANG) > 0) {
            }
        }

        int64_t now_ms = lw_now_ms();
        if (ui.show_password && ui.pass_focused && now_ms - last_blink_ms >= 550) {
            last_blink_ms = now_ms;
            ui.caret_visible = !ui.caret_visible;
            lw_render_pill(&ui);
        }
        if (now_ms - last_clock_ms >= 1000) {
            last_clock_ms = now_ms;
            if (ui.layout.r_clock.w > 0 && ui.layout.r_clock.h > 0) {
                char tbuf[16], dbuf[48];
                lw_format_clock(tbuf, sizeof(tbuf), dbuf, sizeof(dbuf));
                if (strcmp(tbuf, ui.last_time_str) != 0 || strcmp(dbuf, ui.last_date_str) != 0) {
                    lw_ui_render_region(&ui, ui.layout.r_clock.x, ui.layout.r_clock.y,
                                        ui.layout.r_clock.x + ui.layout.r_clock.w,
                                        ui.layout.r_clock.y + ui.layout.r_clock.h);
                }
            }
        }
    }

    g_active_runloop = NULL;
    if (hid != NULL) {
        IOHIDEventSystemClientUnscheduleWithRunLoop(hid, ui.runloop, kCFRunLoopDefaultMode);
        CFRelease(hid);
    }
    if (ui.wid != 0 && !lw_server_dead_pending()) {
        SLSOrderWindow(ui.cid, ui.wid, kCGSOrderOut, 0);
        SLSReleaseWindow(ui.cid, ui.wid);
    }
    if (!use_lock_cache) {
        if (ui.surf)
            CFRelease(ui.surf);
        hls_destroy(ui.renderer);
    }
    if (!is_lock)
        unlink("/tmp/loginwindow.ui");

    if (ui.result == LW_ACTION_AUTH_OK && user_inout != NULL) {
        *user_inout = ui.user;
    }

    return ui.result;
}

/* ---- Session Agent Supervision, Global Shortcut, Logout & Power ---- */

static void write_ready_marker(const char *path, const char *user, uint32_t dw, uint32_t dh,
                               uint32_t seq) {
    FILE *f = fopen(path, "w");
    if (f == NULL)
        return;
    fprintf(f, "ready=1 pid=%d user=%s disp=%ux%u seq=%u cycle=%u\n", (int)getpid(),
            user ? user : "root", dw, dh, seq, g_session_cycle);
    fclose(f);
}

static void lw_ensure_dir_owned(const char *path, mode_t mode, uid_t uid, gid_t gid) {
    if (mkdir(path, mode) == 0) {
        if (geteuid() == 0) {
            (void)chown(path, uid, gid);
        }
        (void)chmod(path, mode);
        return;
    }
    if (errno == EEXIST) {
        struct stat st;
        if (lstat(path, &st) == 0 && S_ISDIR(st.st_mode)) {
            if (geteuid() == 0 && uid != 0 && st.st_uid == 0) {
                (void)chown(path, uid, gid);
                (void)chmod(path, mode);
            }
        }
    }
}

static void lw_ensure_user_home(const lw_user_info_t *uinfo) {
    if (!uinfo || uinfo->home[0] != '/')
        return;

    /* Ensure parent directory (e.g. /Users) exists as 0755 root:0. */
    char parent[256];
    snprintf(parent, sizeof(parent), "%s", uinfo->home);
    char *slash = strrchr(parent, '/');
    if (slash && slash != parent) {
        *slash = '\0';
        (void)mkdir(parent, 0755);
    }

    /* Home directory and standard macOS 26.0 folders and modes. */
    lw_ensure_dir_owned(uinfo->home, 0750, uinfo->uid, uinfo->gid);

    static const struct {
        const char *rel;
        mode_t mode;
    } kHomeDirs[] = {
        {"Desktop", 0700},
        {"Documents", 0700},
        {"Downloads", 0700},
        {"Library", 0700},
        {"Library/Application Support", 0700},
        {"Library/Caches", 0700},
        {"Library/Logs", 0700},
        {"Library/Logs/DiagnosticReports", 0700},
        {"Library/Preferences", 0700},
        {"Movies", 0700},
        {"Music", 0700},
        {"Pictures", 0700},
        {"Public", 0755},
        {"Public/Drop Box", 0733},
    };
    char buf[512];
    for (size_t i = 0; i < sizeof(kHomeDirs) / sizeof(kHomeDirs[0]); i++) {
        int n = snprintf(buf, sizeof(buf), "%s/%s", uinfo->home, kHomeDirs[i].rel);
        if (n > 0 && (size_t)n < sizeof(buf)) {
            lw_ensure_dir_owned(buf, kHomeDirs[i].mode, uinfo->uid, uinfo->gid);
        }
    }
}

static pid_t spawn_session_agent(const char *path, const char *log_path,
                                 const lw_user_info_t *uinfo) {
    if (access(path, X_OK) != 0)
        return -1;

    char user_env[96], log_env[96], home_env[160];
    snprintf(user_env, sizeof(user_env), "USER=%s", uinfo ? uinfo->username : "root");
    snprintf(log_env, sizeof(log_env), "LOGNAME=%s", uinfo ? uinfo->username : "root");
    snprintf(home_env, sizeof(home_env), "HOME=%s",
             (uinfo && uinfo->home[0]) ? uinfo->home : "/var/root");

    char *argv[] = {(char *)path, NULL};
    char *envp[] = {home_env,
                    user_env,
                    log_env,
                    "SHELL=/bin/zsh",
                    "TERM=xterm-256color",
                    "LANG=en_US.UTF-8",
                    "PATH=/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin",
                    NULL};

    if (uinfo && uinfo->uid != 0 && geteuid() == 0) {
        int log_fd = open(log_path, O_WRONLY | O_CREAT | O_APPEND, 0644);
        if (log_fd >= 0) {
            (void)fchown(log_fd, uinfo->uid, uinfo->gid);
        }
        pid_t pid = fork();
        if (pid == 0) {
            (void)setpgid(0, 0);
            int devnull = open("/dev/null", O_RDONLY);
            if (devnull >= 0) {
                (void)dup2(devnull, STDIN_FILENO);
                if (devnull > STDERR_FILENO)
                    close(devnull);
            }
            if (log_fd >= 0) {
                (void)dup2(log_fd, STDOUT_FILENO);
                (void)dup2(log_fd, STDERR_FILENO);
                if (log_fd > STDERR_FILENO)
                    close(log_fd);
            }
            (void)initgroups(uinfo->username, (int)uinfo->gid);
            if (setgid(uinfo->gid) != 0 || setuid(uinfo->uid) != 0) {
                _exit(126);
            }
            if (uinfo->home[0] == '/') {
                (void)chdir(uinfo->home);
            }
            execve(path, argv, envp);
            _exit(127);
        }
        if (log_fd >= 0)
            close(log_fd);
        if (pid > 0) {
            fprintf(stderr, "LOGINWINDOW: launched session agent %s pid=%d uid=%u\n", path,
                    (int)pid, (unsigned)uinfo->uid);
            LW_LOG_INFO("launched session agent %s pid=%d uid=%u", path, (int)pid,
                        (unsigned)uinfo->uid);
            return pid;
        }
        fprintf(stderr, "LOGINWINDOW: failed to fork %s errno=%d\n", path, errno);
        return -1;
    }

    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO, log_path, O_WRONLY | O_CREAT | O_APPEND,
                                     0644);
    posix_spawn_file_actions_addopen(&fa, STDERR_FILENO, log_path, O_WRONLY | O_CREAT | O_APPEND,
                                     0644);

    posix_spawnattr_t attr;
    posix_spawnattr_init(&attr);
    posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP);
    posix_spawnattr_setpgroup(&attr, 0);

    pid_t pid = -1;
    int rc = posix_spawn(&pid, path, &fa, &attr, argv, envp);
    posix_spawnattr_destroy(&attr);
    posix_spawn_file_actions_destroy(&fa);
    if (rc == 0 && pid > 0) {
        fprintf(stderr, "LOGINWINDOW: launched session agent %s pid=%d\n", path, (int)pid);
        LW_LOG_INFO("launched session agent %s pid=%d", path, (int)pid);
        return pid;
    }
    fprintf(stderr, "LOGINWINDOW: failed to launch %s rc=%d\n", path, rc);
    return -1;
}

static void lw_ensure_session_agent(pid_t *pid, pid_t *shared_pid, const char *path,
                                    const char *log_path, const lw_user_info_t *uinfo) {
    if (*pid > 1 && kill(*pid, 0) == 0)
        return;
    *pid = spawn_session_agent(path, log_path, uinfo);
    pthread_mutex_lock(&g_state_mu);
    *shared_pid = *pid;
    pthread_mutex_unlock(&g_state_mu);
}

static pid_t launch_default_terminal(const lw_user_info_t *uinfo) {
    const char *terminal = "/System/Applications/Utilities/Terminal.app/Contents/MacOS/Terminal";
    if (access(terminal, X_OK) != 0)
        return -1;
    int is_gate = (access("/usr/local/share/gate-cmds.sh", F_OK) == 0 ||
                   access("/tmp/eden-no-auto-terminal", F_OK) == 0);
    int force_auto =
        (access("/etc/eden-auto-terminal", F_OK) == 0 ||
         access("/tmp/eden-auto-terminal", F_OK) == 0 || getenv("EDEN_AUTO_TERMINAL") != NULL);
    if (is_gate && !force_auto)
        return -1;
    return spawn_session_agent(terminal, "/tmp/terminal-session.log", uinfo);
}

static int lw_run_helper(const char *path, char *const argv[]) {
    if (access(path, X_OK) != 0)
        return -1;
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    char *envp[] = {"PATH=/usr/sbin:/sbin:/usr/bin:/bin", NULL};
    pid_t pid = -1;
    int rc = posix_spawn(&pid, path, &fa, NULL, argv, envp);
    posix_spawn_file_actions_destroy(&fa);
    if (rc != 0 || pid <= 0)
        return -1;
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static int lw_signal_uid_processes(uid_t uid, int sig) {
    if (uid < 500)
        return 0; /* Never sweep root/system daemon PIDs */
    int mib[3] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL};
    size_t sz = 0;
    if (sysctl(mib, 3, NULL, &sz, NULL, 0) != 0 || sz == 0)
        return 0;
    struct kinfo_proc *procs = (struct kinfo_proc *)malloc(sz + 4096);
    if (!procs)
        return 0;
    size_t cap = sz + 4096;
    if (sysctl(mib, 3, procs, &cap, NULL, 0) != 0) {
        free(procs);
        return 0;
    }
    int count = (int)(cap / sizeof(struct kinfo_proc));
    pid_t self = getpid();
    int alive = 0;
    for (int i = 0; i < count; i++) {
        pid_t p = procs[i].kp_proc.p_pid;
        uid_t u = procs[i].kp_eproc.e_ucred.cr_uid;
        if (p <= 1 || p == self)
            continue;
        if (u == uid) {
            if (sig > 0)
                (void)kill(p, sig);
            if (kill(p, 0) == 0)
                alive++;
        }
    }
    free(procs);
    return alive;
}

typedef int (*lw_proc_pidpath_fn)(int, void *, uint32_t);

static int lw_pid_is_gui_app(pid_t pid) {
    static lw_proc_pidpath_fn pidpath_fn = NULL;
    static int resolved = 0;
    if (!resolved) {
        resolved = 1;
        pidpath_fn = (lw_proc_pidpath_fn)dlsym(RTLD_DEFAULT, "proc_pidpath");
    }
    if (!pidpath_fn || pid <= 1)
        return 0;
    char path[PATH_MAX];
    path[0] = '\0';
    if (pidpath_fn((int)pid, path, (uint32_t)sizeof(path)) <= 0)
        return 0;
    static const char marker[] = ".app/Contents/MacOS/";
    const char *app = strstr(path, marker);
    if (!app)
        return 0;
    return app[sizeof(marker) - 1] != '\0';
}

/* Snapshot the user's open GUI applications that should be asked to quit
 * before logout/restart/shut down.  Only processes that are real GUI app
 * bundles are asked to quit and waited for; shells, sleep and other
 * background processes are ended after the GUI apps agree.  The session
 * agents (Dock, SystemUIServer) and loginwindow itself stay alive until the
 * request is confirmed, so an app that cancels leaves the session intact. */
static int lw_collect_user_apps(uid_t uid, pid_t exclude1, pid_t exclude2, pid_t *out,
                                int max_out) {
    if (uid < 500 || !out || max_out <= 0)
        return 0;
    int mib[3] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL};
    size_t sz = 0;
    if (sysctl(mib, 3, NULL, &sz, NULL, 0) != 0 || sz == 0)
        return 0;
    sz += sz / 8 + sizeof(struct kinfo_proc) * 4;
    struct kinfo_proc *procs = (struct kinfo_proc *)malloc(sz);
    if (!procs)
        return 0;
    if (sysctl(mib, 3, procs, &sz, NULL, 0) != 0) {
        free(procs);
        return 0;
    }
    int count = (int)(sz / sizeof(struct kinfo_proc));
    pid_t self = getpid();
    int n = 0;
    for (int i = 0; i < count && n < max_out; i++) {
        pid_t p = procs[i].kp_proc.p_pid;
        uid_t u = procs[i].kp_eproc.e_ucred.cr_uid;
        if (p <= 1 || p == self || p == exclude1 || p == exclude2)
            continue;
        if (u != uid)
            continue;
        if (procs[i].kp_proc.p_stat == SZOMB)
            continue;
        const char *comm = procs[i].kp_proc.p_comm;
        if (strcmp(comm, "Dock") == 0 || strcmp(comm, "SystemUIServer") == 0 ||
            strcmp(comm, "loginwindow") == 0)
            continue;
        if (!lw_pid_is_gui_app(p))
            continue;
        out[n++] = p;
    }
    free(procs);
    return n;
}

static void lw_show_black_curtain(mach_port_t carender) {
    int phys_w = g_last_disp_w ? (int)g_last_disp_w : (int)CA_DEFAULT_DISP_WIDTH;
    int phys_h = g_last_disp_h ? (int)g_last_disp_h : (int)CA_DEFAULT_DISP_HEIGHT;
    if (carender == MACH_PORT_NULL || phys_w <= 0 || phys_h <= 0)
        return;

    int w = phys_w, h = phys_h, bpe = 4, bpr_i = w * bpe;
    int pf = (int)0x42475241; /* 'BGRA' */
    CFMutableDictionaryRef props = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 5, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!props)
        return;
    CFNumberRef nW = CFNumberCreate(NULL, kCFNumberIntType, &w);
    CFNumberRef nH = CFNumberCreate(NULL, kCFNumberIntType, &h);
    CFNumberRef nBPE = CFNumberCreate(NULL, kCFNumberIntType, &bpe);
    CFNumberRef nBPR = CFNumberCreate(NULL, kCFNumberIntType, &bpr_i);
    CFNumberRef nPF = CFNumberCreate(NULL, kCFNumberIntType, &pf);
    CFDictionarySetValue(props, kIOSurfaceWidth, nW);
    CFDictionarySetValue(props, kIOSurfaceHeight, nH);
    CFDictionarySetValue(props, kIOSurfaceBytesPerElement, nBPE);
    CFDictionarySetValue(props, kIOSurfaceBytesPerRow, nBPR);
    CFDictionarySetValue(props, kIOSurfacePixelFormat, nPF);
    IOSurfaceRef surf = IOSurfaceCreate(props);
    CFRelease(nW);
    CFRelease(nH);
    CFRelease(nBPE);
    CFRelease(nBPR);
    CFRelease(nPF);
    CFRelease(props);
    if (!surf)
        return;
    IOSurfaceLock(surf, 0, NULL);
    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(surf);
    size_t bpr = IOSurfaceGetBytesPerRow(surf);
    if (base && bpr >= (size_t)phys_w * 4u) {
        for (int y = 0; y < phys_h; y++) {
            uint32_t *row = (uint32_t *)(void *)(base + (size_t)y * bpr);
            for (int x = 0; x < phys_w; x++)
                row[x] = 0xFF000000u; /* opaque black BGRA */
        }
    }
    IOSurfaceUnlock(surf, 0, NULL);

    CGSConnectionID cid = SLSMainConnectionID();
    CGRect localR = CGRectMake(0, 0, phys_w, phys_h);
    CGSRegionRef rgn = NULL;
    if (cid == 0 || SLSNewRegionWithRect(&localR, &rgn) != kSLSErrorSuccess || !rgn) {
        CFRelease(surf);
        return;
    }
    CGSWindowID wid = 0;
    if (SLSNewWindow(cid, 2, 0.0f, 0.0f, rgn, &wid) != kSLSErrorSuccess || wid == 0) {
        SLSReleaseRegion(rgn);
        CFRelease(surf);
        return;
    }
    SLSReleaseRegion(rgn);
    if (lw_win_set_surface(carender, wid, surf) == 0) {
        /* Shielding level survives SLSSessionReset so the screen stays black
         * throughout teardown and /sbin/poweroff without flashing wallpaper. */
        lw_win_set_level(carender, wid, LW_SHIELDING_LEVEL, 1);
        (void)SLSWindowSetBackdropMaterial(cid, wid, SLBackdropMaterialNone,
                                           SLBackdropAppearanceDark, 0.0f, 0.0f, 0.0f);
        SLSOrderWindow(cid, wid, kCGSOrderAbove, 0);
        lw_win_flush_rect(carender, wid, 0, 0, phys_w, phys_h);
    } else {
        SLSReleaseWindow(cid, wid);
        CFRelease(surf);
    }
}

static long lw_teardown_session(uid_t uid, int is_power_action) {
    int64_t t0 = lw_now_ms();
    lw_set_state(LW_STATE_LOGGING_OUT);

    /* 1. Stop supervising and send SIGTERM to session agents (and their pgroups)
     *    as well as all gui/<uid> user processes so non-KeepAlive apps exit and
     *    are reaped by launchd before bootout removes the domain records. */
    pid_t tracked[3] = {g_dock_pid, g_sui_pid, g_term_pid};
    for (int i = 0; i < 3; i++) {
        if (tracked[i] > 1) {
            (void)kill(-tracked[i], SIGTERM);
            (void)kill(tracked[i], SIGTERM);
        }
    }
    (void)lw_signal_uid_processes(uid, SIGTERM);

    const int64_t pre_bootout_ms = is_power_action ? 250 : 350;
    while (lw_now_ms() - t0 < pre_bootout_ms) {
        int st = 0;
        pid_t reaped;
        while ((reaped = waitpid(-1, &st, WNOHANG)) > 0) {
            for (int i = 0; i < 3; i++) {
                if (tracked[i] == reaped)
                    tracked[i] = -1;
            }
        }
        if (lw_signal_uid_processes(uid, 0) == 0)
            break;
        usleep(15000);
    }

    /* 2. Invoke launchctl bootout gui/<uid> so launchd stops respawning any
     *    KeepAlive jobs and tears down the gui/<uid> domain cleanly. */
    char domain[32];
    snprintf(domain, sizeof(domain), "gui/%u", (unsigned)uid);
    char *bootout_argv[] = {(char *)LW_LAUNCHCTL_BIN, "bootout", domain, NULL};
    int brc = lw_run_helper(LW_LAUNCHCTL_BIN, bootout_argv);
    fprintf(stderr, "LOGINWINDOW: launchctl bootout %s rc=%d\n", domain, brc);
    LW_LOG_INFO("launchctl bootout %s rc=%d", domain, brc);

    /* 3. Signal any remaining uid processes and wait in a bounded post-bootout
     *    grace window so both live processes and exiting (Z) zombies are fully
     *    reaped by launchd/loginwindow even on slower TCG hosts. */
    (void)lw_signal_uid_processes(uid, SIGTERM);

    int64_t t_post = lw_now_ms();
    int escalated = 0;
    const int64_t post_limit_ms = is_power_action ? 800 : 2500;
    const int64_t sigkill_after_ms = is_power_action ? 250 : 500;
    while (lw_now_ms() - t_post < post_limit_ms) {
        int st = 0;
        pid_t reaped;
        while ((reaped = waitpid(-1, &st, WNOHANG)) > 0) {
            for (int i = 0; i < 3; i++) {
                if (tracked[i] == reaped)
                    tracked[i] = -1;
            }
        }

        int any_tracked = 0;
        for (int i = 0; i < 3; i++) {
            if (tracked[i] > 1) {
                if (kill(tracked[i], 0) != 0 && errno == ESRCH)
                    tracked[i] = -1;
                else
                    any_tracked = 1;
            }
        }
        int uid_alive = lw_signal_uid_processes(uid, 0);
        if (!any_tracked && uid_alive == 0)
            break;

        if (!escalated && lw_now_ms() - t_post >= sigkill_after_ms) {
            escalated = 1;
            for (int i = 0; i < 3; i++) {
                if (tracked[i] > 1) {
                    (void)kill(-tracked[i], SIGKILL);
                    (void)kill(tracked[i], SIGKILL);
                }
            }
            (void)lw_signal_uid_processes(uid, SIGKILL);
        }
        usleep(15000);
    }

    /* 4. Reset SkyLightServer session state to guarantee 0 leaked windows/IOSurfaces */
    CGSConnectionID cid = SLSMainConnectionID();
    if (cid != 0) {
        int srr = SLSSessionReset(cid, 0);
        fprintf(stderr, "LOGINWINDOW: SLSSessionReset cid=%d rc=%d\n", cid, srr);
        LW_LOG_INFO("SLSSessionReset cid=%d rc=%d", cid, srr);
    }

    /* Final reap of any remaining children */
    int st = 0;
    while (waitpid(-1, &st, WNOHANG) > 0) {
    }

    pthread_mutex_lock(&g_state_mu);
    g_dock_pid = -1;
    g_sui_pid = -1;
    g_term_pid = -1;
    pthread_mutex_unlock(&g_state_mu);

    unlink("/tmp/loginwindow.ready");
    unlink("/var/run/loginwindow.ready");
    unlink("/tmp/dock.ready");
    unlink("/tmp/systemuiserver.ready");

    long elapsed = (long)(lw_now_ms() - t0);
    pthread_mutex_lock(&g_state_mu);
    g_last_logout_ms = elapsed;
    pthread_mutex_unlock(&g_state_mu);

    fprintf(stderr, "LOGINWINDOW: logout complete uid=%u elapsed_ms=%ld\n", (unsigned)uid, elapsed);
    LW_LOG_INFO("logout complete uid=%u elapsed_ms=%ld", (unsigned)uid, elapsed);
    return elapsed;
}

static void lw_trigger_power(int is_reboot) {
    const char *bin = is_reboot ? LW_REBOOT_BIN : LW_POWEROFF_BIN;
    lw_set_state(LW_STATE_POWERING);
    lw_cleanup_notify();
    fprintf(stderr, "LOGINWINDOW: triggering %s\n", bin);
    LW_LOG_INFO("triggering %s", bin);
    /* Flush dirty buffers and let the control-socket client exit cleanly before halt.
     * Do not pass -q: /sbin/reboot and /sbin/poweroff must terminate user processes,
     * sync and unmount HFS+ before reboot(2), or the next boot sees a dirty root
     * and cannot mount it. */
    sync();
    usleep(50000);
    sync();

    char *argv[] = {(char *)bin, NULL};
    char *envp[] = {"PATH=/usr/sbin:/sbin:/usr/bin:/bin", NULL};
    pid_t pid = -1;
    int rc = posix_spawn(&pid, bin, NULL, NULL, argv, envp);
    if (rc != 0) {
        fprintf(stderr, "LOGINWINDOW: posix_spawn(%s) failed rc=%d\n", bin, rc);
        LW_LOG_ERROR("posix_spawn(%s) failed rc=%d", bin, rc);
        return;
    }
    /* Stay resident quietly while the OS shuts down so launchd does not respawn us */
    while (!g_stop)
        usleep(100000);
}

/* Global HID monitor during active session for Ctrl+Cmd+Q lock shortcut */
typedef struct lw_session_hid {
    int ctrl_down;
    int cmd_down;
    volatile int want_lock;
} lw_session_hid_t;

static void lw_session_hid_cb(void *target, void *refcon, void *sender, IOHIDEventRef event) {
    (void)target;
    (void)sender;
    lw_session_hid_t *sh = (lw_session_hid_t *)refcon;
    if (!sh || !event)
        return;
    if (IOHIDEventGetType(event) != kIOHIDEventTypeKeyboard)
        return;

    CFIndex usage = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardUsage);
    CFIndex down = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardDown);
    if (usage == 0xE0 || usage == 0xE4) {
        sh->ctrl_down = down ? 1 : 0;
    } else if (usage == 0xE3 || usage == 0xE7) {
        sh->cmd_down = down ? 1 : 0;
    } else if (down && usage == 0x14 && sh->ctrl_down && sh->cmd_down) {
        /* Ctrl+Cmd+Q -> Lock Screen */
        sh->want_lock = 1;
        lw_wake_main();
    }
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    g_oslog = os_log_create("com.apple.loginwindow", "session");
    setvbuf(stderr, NULL, _IONBF, 0);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGTERM, on_sig);
    signal(SIGINT, on_sig);
    signal(SIGUSR1, on_sig);
    signal(SIGUSR2, on_sig);

    mach_port_t self_svc = MACH_PORT_NULL;
    kern_return_t kr = bootstrap_check_in(bootstrap_port, "com.apple.loginwindow", &self_svc);
    fprintf(stderr, "LOGINWINDOW: checkin com.apple.loginwindow kr=%d port=%u\n", (int)kr,
            self_svc);
    LW_LOG_INFO("checkin com.apple.loginwindow kr=%d port=%u", (int)kr, self_svc);

    lw_start_ctrl_server();

    if (notify_register_check(LW_LOCK_NOTIFY_NAME, &g_lock_notify_tok) == NOTIFY_STATUS_OK) {
        lw_drain_lock_notify();
        fprintf(stderr, "LOGINWINDOW: listening for Darwin notification %s\n", LW_LOCK_NOTIFY_NAME);
        LW_LOG_INFO("listening for Darwin notification %s", LW_LOCK_NOTIFY_NAME);
    } else {
        g_lock_notify_tok = -1;
        fprintf(stderr, "LOGINWINDOW: notify_register_check(%s) failed\n", LW_LOCK_NOTIFY_NAME);
        LW_LOG_ERROR("notify_register_check(%s) failed", LW_LOCK_NOTIFY_NAME);
    }

    mach_port_t carender = MACH_PORT_NULL;
    for (int i = 0; i < 600 && !g_stop; i++) {
        kr = bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &carender);
        if (kr == KERN_SUCCESS && carender != MACH_PORT_NULL)
            break;
        usleep(i < 10 ? 5000 : (i < 30 ? 15000 : 25000));
    }

    if (carender == MACH_PORT_NULL) {
        fprintf(stderr, "LOGINWINDOW: CARenderServer unavailable; staying idle\n");
        LW_LOG_ERROR("CARenderServer unavailable; staying idle");
        lw_emit_ready_oslog("loginwindow ready state=idle carender=unavailable");
        write_ready_marker("/tmp/loginwindow.ready", "root", 0, 0, 0);
        while (!g_stop)
            sleep(30);
        lw_cleanup_notify();
        return 0;
    }

    if (notify_register_check(LW_SKYLIGHT_STATE_NOTIFY, &g_srv_state_tok) == NOTIFY_STATUS_OK) {
        g_srv_state_gen = 1;
        lw_server_publish_state(g_srv_state_gen);
    } else {
        g_srv_state_tok = -1;
        fprintf(stderr, "LOGINWINDOW: notify_register_check(%s) failed\n",
                LW_SKYLIGHT_STATE_NOTIFY);
    }
    (void)lw_server_watch_attach(carender);
    g_srv_last_ready_ms = lw_now_ms();
    int first_boot = 1;

    while (!g_stop) {
        lw_user_info_t uinfo;
        lw_pick_login_user(&uinfo);

        pthread_mutex_lock(&g_state_mu);
        strncpy(g_cur_user, uinfo.username, sizeof(g_cur_user) - 1);
        g_cur_user[sizeof(g_cur_user) - 1] = '\0';
        g_cur_uid = uinfo.uid;
        g_cur_gid = uinfo.gid;
        pthread_mutex_unlock(&g_state_mu);

        /* ---- Phase 1: Login Screen (or opt-in auto-login on first boot) ---- */
        if (first_boot && lw_should_autologin()) {
            first_boot = 0;
            fprintf(stderr, "LOGINWINDOW: opt-in auto-login active (bypassing login prompt)\n");
            LW_LOG_INFO("opt-in auto-login active");
        } else {
            first_boot = 0;
            lw_action_t act = lw_run_auth_screen(&carender, 0, &uinfo);
            if (g_stop)
                break;
            if (act == LW_ACTION_RESTART) {
                lw_trigger_power(1);
                break;
            }
            if (act == LW_ACTION_SHUTDOWN) {
                lw_trigger_power(0);
                break;
            }
            if (act != LW_ACTION_AUTH_OK) {
                fprintf(stderr,
                        "LOGINWINDOW: graphical login unavailable; falling back to %s session\n",
                        uinfo.username);
            }
        }

        /* ---- Phase 2: Active Desktop Session ---- */
        lw_ensure_user_home(&uinfo);
        pthread_mutex_lock(&g_state_mu);
        g_session_cycle++;
        g_state = LW_STATE_SESSION;
        pthread_mutex_unlock(&g_state_mu);

        ca_msg_desktop_ctrl_rep_t rep;
        memset(&rep, 0, sizeof(rep));
        int st = lw_wait_desktop_session_ready(&carender, &rep);
        if (g_stop)
            break;
        fprintf(stderr,
                "LOGINWINDOW: desktop session ready st=%d user=%s uid=%u cycle=%u "
                "disp=%ux%u cursor=%d,%d seq=%u crc=0x%08x\n",
                st, uinfo.username, (unsigned)uinfo.uid, g_session_cycle, rep.disp_width,
                rep.disp_height, rep.cursor_x, rep.cursor_y, rep.present_seq, rep.frame_crc);
        {
            char ready_msg[256];
            snprintf(ready_msg, sizeof(ready_msg),
                     "loginwindow desktop session ready st=%d user=%s disp=%ux%u cursor=%d,%d "
                     "seq=%u crc=0x%08x",
                     st, uinfo.username, rep.disp_width, rep.disp_height, rep.cursor_x,
                     rep.cursor_y, rep.present_seq, rep.frame_crc);
            lw_emit_ready_oslog(ready_msg);
        }
        write_ready_marker("/tmp/loginwindow.ready", uinfo.username, rep.disp_width,
                           rep.disp_height, rep.present_seq);
        write_ready_marker("/var/run/loginwindow.ready", uinfo.username, rep.disp_width,
                           rep.disp_height, rep.present_seq);

        /* Launch & supervise CoreServices session agents */
        pid_t dock_pid = spawn_session_agent(LW_DOCK_BIN, "/tmp/dock.log", &uinfo);
        pid_t sui_pid = spawn_session_agent(LW_SUI_BIN, "/tmp/systemuiserver.log", &uinfo);
        pid_t term_pid = launch_default_terminal(&uinfo);

        pthread_mutex_lock(&g_state_mu);
        g_dock_pid = dock_pid;
        g_sui_pid = sui_pid;
        g_term_pid = term_pid;
        pthread_mutex_unlock(&g_state_mu);

        /* Attach global HID monitor for Ctrl+Cmd+Q lock shortcut */
        lw_session_hid_t shid;
        memset(&shid, 0, sizeof(shid));
        IOHIDEventSystemClientRef hid = IOHIDEventSystemClientCreateWithType(
            kCFAllocatorDefault, kIOHIDEventSystemClientTypeMonitor, NULL);
        CFRunLoopRef srl = CFRunLoopGetCurrent();
        g_active_runloop = srl;
        if (hid != NULL) {
            IOHIDEventSystemClientRegisterEventCallback(hid, lw_session_hid_cb, NULL, &shid);
            IOHIDEventSystemClientScheduleWithRunLoop(hid, srl, kCFRunLoopDefaultMode);
        }

        lw_action_t session_exit_action = LW_ACTION_NONE;
        lw_action_t pending_exit_action = LW_ACTION_NONE;
        pid_t pending_targets[128];
        int pending_target_count = 0;
        int64_t pending_deadline_ms = 0;
        int64_t last_tick_ms = lw_now_ms();
        lw_set_pending_action(LW_ACTION_NONE);

        while (!g_stop && session_exit_action == LW_ACTION_NONE) {
            lw_drain_wake_pipe();

            if (lw_server_dead_pending()) {
                if (lw_server_recover(&carender, 2) == 0) {
                    last_tick_ms = lw_now_ms();
                    fprintf(stderr,
                            "LOGINWINDOW: desktop session restored after SkyLightServer restart\n");
                    LW_LOG_INFO("desktop session restored after SkyLightServer restart");
                }
            }

            /* Handle control socket commands */
            lw_cmd_req_t *req;
            while ((req = lw_cmd_pop()) != NULL) {
                if (req->type == LW_CMD_LOCK) {
                    lw_cmd_complete(req, "OK locked\n");
                    shid.want_lock = 1;
                } else if (req->type == LW_CMD_LOGOUT || req->type == LW_CMD_RESTART ||
                           req->type == LW_CMD_SHUTDOWN) {
                    if (pending_exit_action != LW_ACTION_NONE) {
                        lw_cmd_complete(req, "ERR busy\n");
                        continue;
                    }
                    lw_action_t want = LW_ACTION_LOGOUT;
                    const char *ok_reply = "OK logging_out\n";
                    if (req->type == LW_CMD_RESTART) {
                        want = LW_ACTION_RESTART;
                        ok_reply = "OK restarting\n";
                    } else if (req->type == LW_CMD_SHUTDOWN) {
                        want = LW_ACTION_SHUTDOWN;
                        ok_reply = "OK shutting_down\n";
                    }
                    pending_exit_action = want;
                    pending_target_count = lw_collect_user_apps(
                        uinfo.uid, dock_pid, sui_pid, pending_targets,
                        (int)(sizeof(pending_targets) / sizeof(pending_targets[0])));
                    pending_deadline_ms =
                        lw_now_ms() + ((want == LW_ACTION_SHUTDOWN || want == LW_ACTION_RESTART)
                                           ? 1500
                                           : 10000);
                    lw_set_pending_action(want);
                    fprintf(stderr, "LOGINWINDOW: %s requested; asking %d running app(s) to quit\n",
                            want == LW_ACTION_RESTART
                                ? "restart"
                                : (want == LW_ACTION_SHUTDOWN ? "shut down" : "log out"),
                            pending_target_count);
                    LW_LOG_INFO("%s requested; asking %d app(s) to quit",
                                want == LW_ACTION_RESTART
                                    ? "restart"
                                    : (want == LW_ACTION_SHUTDOWN ? "shut down" : "log out"),
                                pending_target_count);
                    /* Reply before signaling user apps: the caller may itself be
                     * a uid process, and must be able to read its reply and exit
                     * before the quit sweep reaches it. */
                    lw_cmd_complete(req, ok_reply);
                    if (pending_target_count > 0) {
                        usleep(100000);
                        for (int i = 0; i < pending_target_count; i++)
                            (void)kill(pending_targets[i], SIGTERM);
                    }
                    if (pending_target_count == 0) {
                        lw_set_pending_action(LW_ACTION_NONE);
                        session_exit_action = pending_exit_action;
                        pending_exit_action = LW_ACTION_NONE;
                    }
                    break;
                } else if (req->type == LW_CMD_QUITCANCEL) {
                    if (pending_exit_action == LW_ACTION_NONE) {
                        lw_cmd_complete(req, "ERR not_pending\n");
                    } else {
                        int asked = 0;
                        for (int i = 0; i < pending_target_count; i++) {
                            if (pending_targets[i] == req->peer_pid) {
                                asked = 1;
                                break;
                            }
                        }
                        if (!asked) {
                            fprintf(stderr,
                                    "LOGINWINDOW: quit cancel rejected from pid=%d uid=%u "
                                    "(not asked)\n",
                                    (int)req->peer_pid, (unsigned)req->peer_uid);
                            lw_cmd_complete(req, "ERR not_asked\n");
                        } else {
                            pending_exit_action = LW_ACTION_NONE;
                            pending_target_count = 0;
                            lw_set_pending_action(LW_ACTION_NONE);
                            lw_cmd_complete(req, "OK canceled\n");
                            fprintf(stderr,
                                    "LOGINWINDOW: quit canceled by application pid=%d; "
                                    "keeping session\n",
                                    (int)req->peer_pid);
                            LW_LOG_INFO("quit canceled by an application");
                        }
                    }
                } else if (req->type == LW_CMD_AUTH) {
                    lw_cmd_complete(req, "ERR already_authenticated\n");
                } else {
                    lw_cmd_complete(req, "ERR unsupported\n");
                }
            }
            if (session_exit_action != LW_ACTION_NONE || g_stop)
                break;

            if (g_sig_logout) {
                g_sig_logout = 0;
                pending_exit_action = LW_ACTION_NONE;
                pending_target_count = 0;
                lw_set_pending_action(LW_ACTION_NONE);
                session_exit_action = LW_ACTION_LOGOUT;
                break;
            }
            if (g_lock_notify_tok >= 0) {
                int chk = 0;
                if (notify_check(g_lock_notify_tok, &chk) == NOTIFY_STATUS_OK && chk) {
                    fprintf(stderr, "LOGINWINDOW: received %s notification\n", LW_LOCK_NOTIFY_NAME);
                    LW_LOG_INFO("received %s notification", LW_LOCK_NOTIFY_NAME);
                    shid.want_lock = 1;
                }
            }
            if (g_sig_lock || shid.want_lock) {
                g_sig_lock = 0;
                shid.want_lock = 0;
                shid.ctrl_down = 0;
                shid.cmd_down = 0;
                /* Detach session HID while lock screen grabs input */
                if (hid != NULL) {
                    IOHIDEventSystemClientUnscheduleWithRunLoop(hid, srl, kCFRunLoopDefaultMode);
                }
                lw_action_t lact = lw_run_auth_screen(&carender, 1, &uinfo);
                lw_drain_lock_notify();
                shid.ctrl_down = 0;
                shid.cmd_down = 0;
                shid.want_lock = 0;
                if (hid != NULL) {
                    g_active_runloop = srl;
                    IOHIDEventSystemClientScheduleWithRunLoop(hid, srl, kCFRunLoopDefaultMode);
                }
                if (lact == LW_ACTION_AUTH_OK) {
                    lw_set_state(LW_STATE_SESSION);
                    send_desktop_control(carender, CA_DESKTOP_ACT_SESSION_READY, "Desktop", NULL);
                    /* Dock and SystemUIServer exit after a server restart and are
                     * reaped while the shield is up; bring them back on unlock. */
                    lw_ensure_session_agent(&dock_pid, &g_dock_pid, LW_DOCK_BIN, "/tmp/dock.log",
                                            &uinfo);
                    lw_ensure_session_agent(&sui_pid, &g_sui_pid, LW_SUI_BIN,
                                            "/tmp/systemuiserver.log", &uinfo);
                    last_tick_ms = lw_now_ms();
                } else if (lact == LW_ACTION_LOGOUT || lact == LW_ACTION_RESTART ||
                           lact == LW_ACTION_SHUTDOWN) {
                    session_exit_action = lact;
                    break;
                }
            }

            /* Non-blocking agent crash-restart isolation */
            int wstatus = 0;
            pid_t exited;
            while ((exited = waitpid(-1, &wstatus, WNOHANG)) > 0) {
                if (exited == dock_pid) {
                    fprintf(stderr,
                            "LOGINWINDOW: Dock pid=%d exited status=%d; restarting isolated\n",
                            (int)exited, wstatus);
                    LW_LOG_ERROR("Dock pid=%d exited status=%d; restarting", (int)exited, wstatus);
                    usleep(150000);
                    dock_pid = spawn_session_agent(LW_DOCK_BIN, "/tmp/dock.log", &uinfo);
                    pthread_mutex_lock(&g_state_mu);
                    g_dock_pid = dock_pid;
                    pthread_mutex_unlock(&g_state_mu);
                } else if (exited == sui_pid) {
                    fprintf(stderr,
                            "LOGINWINDOW: SystemUIServer pid=%d exited status=%d; restarting "
                            "isolated\n",
                            (int)exited, wstatus);
                    LW_LOG_ERROR("SystemUIServer pid=%d exited status=%d; restarting", (int)exited,
                                 wstatus);
                    usleep(150000);
                    sui_pid = spawn_session_agent(LW_SUI_BIN, "/tmp/systemuiserver.log", &uinfo);
                    pthread_mutex_lock(&g_state_mu);
                    g_sui_pid = sui_pid;
                    pthread_mutex_unlock(&g_state_mu);
                } else if (exited == term_pid) {
                    term_pid = -1;
                    pthread_mutex_lock(&g_state_mu);
                    g_term_pid = -1;
                    pthread_mutex_unlock(&g_state_mu);
                }
            }

            int64_t now_ms = lw_now_ms();
            if (pending_exit_action != LW_ACTION_NONE) {
                int alive = 0;
                for (int i = 0; i < pending_target_count; i++) {
                    if (kill(pending_targets[i], 0) == 0)
                        alive++;
                }
                if (alive == 0) {
                    lw_set_pending_action(LW_ACTION_NONE);
                    session_exit_action = pending_exit_action;
                    pending_exit_action = LW_ACTION_NONE;
                    pending_target_count = 0;
                    break;
                }
                if (now_ms >= pending_deadline_ms) {
                    if (pending_exit_action == LW_ACTION_SHUTDOWN ||
                        pending_exit_action == LW_ACTION_RESTART) {
                        fprintf(stderr,
                                "LOGINWINDOW: %d app(s) still open after 10s; proceeding with %s\n",
                                alive,
                                pending_exit_action == LW_ACTION_RESTART ? "restart" : "shutdown");
                        LW_LOG_INFO("proceeding with %s after 10s quit grace",
                                    pending_exit_action == LW_ACTION_RESTART ? "restart"
                                                                             : "shutdown");
                        lw_set_pending_action(LW_ACTION_NONE);
                        session_exit_action = pending_exit_action;
                        pending_exit_action = LW_ACTION_NONE;
                        pending_target_count = 0;
                        break;
                    }
                    fprintf(stderr,
                            "LOGINWINDOW: quit request timed out with %d app(s) still "
                            "open; keeping session\n",
                            alive);
                    LW_LOG_INFO("quit request timed out; keeping session");
                    pending_exit_action = LW_ACTION_NONE;
                    pending_target_count = 0;
                    lw_set_pending_action(LW_ACTION_NONE);
                }
            }
            if (now_ms - last_tick_ms >= 30000) {
                last_tick_ms = now_ms;
                send_desktop_control(carender, CA_DESKTOP_ACT_TICK, NULL, NULL);
            }

            CFRunLoopRunInMode(kCFRunLoopDefaultMode,
                               (pending_exit_action != LW_ACTION_NONE) ? 0.1 : 1.0, true);
        }

        g_active_runloop = NULL;
        lw_set_pending_action(LW_ACTION_NONE);
        if (hid != NULL) {
            IOHIDEventSystemClientUnscheduleWithRunLoop(hid, srl, kCFRunLoopDefaultMode);
            CFRelease(hid);
        }

        if (g_stop)
            break;

        /* ---- Phase 3: Graceful Teardown & Power / Return to Login ---- */
        int is_power_action =
            (session_exit_action == LW_ACTION_SHUTDOWN || session_exit_action == LW_ACTION_RESTART);
        if (is_power_action) {
            lw_show_black_curtain(carender);
        }
        lw_teardown_session(uinfo.uid, is_power_action);

        if (session_exit_action == LW_ACTION_RESTART) {
            lw_trigger_power(1);
            break;
        }
        if (session_exit_action == LW_ACTION_SHUTDOWN) {
            lw_trigger_power(0);
            break;
        }
        /* LW_ACTION_LOGOUT -> loop back cleanly to LW_STATE_LOGIN! */
    }

    lw_cleanup_notify();
    if (g_ctrl_listen_fd >= 0) {
        close(g_ctrl_listen_fd);
        unlink(LW_CTRL_SOCK_PATH);
    }
    if (carender != MACH_PORT_NULL)
        mach_port_deallocate(mach_task_self(), carender);
    return 0;
}
