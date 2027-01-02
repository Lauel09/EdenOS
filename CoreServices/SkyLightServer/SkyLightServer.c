/* SkyLightServer -- guest SkyLight endpoints (CANON Phase 4C).
 * Clean room: service names Docs/specs/skylight-bootstrap.md; MIG wire
 * shapes Docs/specs/skylight-mig.md from host probes
 * tools/tests/skylight-probe{,2}/host-trace.txt. No Apple code copied.
 * Anything the specs do not define gets a MIG_BAD_ID error reply. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <math.h>
#include <signal.h>
#include <spawn.h>
#include <errno.h>
#include <pthread.h>
#include <time.h>
#include <fcntl.h>

extern char **environ;
#include <sys/event.h>
#if __has_include(<libproc.h>)
#include <libproc.h>
#else
extern int proc_name(int pid, void *buffer, uint32_t buffersize);
#endif
#include <mach/mach.h>
#include <mach/message.h>
#include <mach/vm_map.h>
#include <mach/mig_errors.h>
#include <mach/task.h>
#include <servers/bootstrap.h>
#include <notify.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/hid/IOHIDEventTypes.h>
#include <IOKit/hid/IOHIDEventFieldDefs.h>
#include <IOKit/hidsystem/IOHIDEventSystemClient.h>
#include <IOKit/hidsystem/IOHIDServiceClient.h>
#include <IOSurface/IOSurfaceRef.h>
#include <eden/HarmonyMetrics.h>
#include "CARenderProto.h"
#include "CARenderServerCore.h"
#include <CoreUI/HarmonyTheme.h>
#include "SLCursorWire.h"
#include "SLBackdropBlur.h"
#include "SLTransitionWire.h"
#include "SLSessionWire.h"
#include "SLTapWire.h"
#include "SLNotifyWire.h"
#include "SLHotkeyWire.h"
#include "SLSpaceWire.h"
#include "SLWireCheck.h"
#include "SLRegionWire.h"
#include "SLFocusPolicy.h"

/* Structured unified logging (libsystem_trace -> /var/run/logd.sock) */
typedef struct os_log_s *eden_os_log_t;
extern eden_os_log_t os_log_create(const char *subsystem, const char *category);
extern void _os_log_internal(void *dso, eden_os_log_t log, uint8_t type, const char *fmt, ...);
extern void _os_log_info(void *dso, eden_os_log_t log, const char *fmt, ...);
extern void _os_log_error(void *dso, eden_os_log_t log, const char *fmt, ...);
#define SKY_LOG(fmt, ...) _os_log_internal(NULL, g_sky_oslog, 0x00, (fmt), ##__VA_ARGS__)
#define SKY_LOG_INFO(fmt, ...) _os_log_info(NULL, g_sky_oslog, (fmt), ##__VA_ARGS__)
#define SKY_LOG_ERROR(fmt, ...) _os_log_error(NULL, g_sky_oslog, (fmt), ##__VA_ARGS__)

eden_os_log_t g_sky_oslog = NULL;

static void *sky_ready_oslog_thread(void *arg) {
    char *msg = (char *)arg;
    if (access("/var/run/logd.sock", F_OK) != 0) {
        int kq = kqueue();
        int dirfd = open("/var/run", O_RDONLY);
        if (kq >= 0 && dirfd >= 0) {
            struct kevent chg, ev;
            EV_SET(&chg, (uintptr_t)dirfd, EVFILT_VNODE, EV_ADD | EV_CLEAR,
                   NOTE_WRITE | NOTE_EXTEND | NOTE_LINK, 0, NULL);
            (void)kevent(kq, &chg, 1, NULL, 0, NULL);
            struct timespec ts = {10, 0};
            while (access("/var/run/logd.sock", F_OK) != 0) {
                int n = kevent(kq, NULL, 0, &ev, 1, &ts);
                if (n <= 0)
                    break;
            }
        }
        if (dirfd >= 0)
            close(dirfd);
        if (kq >= 0)
            close(kq);
    }
    SKY_LOG("%s", msg);
    free(msg);
    return NULL;
}

static void sky_emit_ready_oslog(const char *msg) {
    if (access("/var/run/logd.sock", F_OK) == 0) {
        SKY_LOG("%s", msg);
        return;
    }
    char *copy = strdup(msg);
    if (!copy) {
        SKY_LOG("%s", msg);
        return;
    }
    pthread_t th;
    if (pthread_create(&th, NULL, sky_ready_oslog_thread, copy) == 0) {
        pthread_detach(th);
    } else {
        SKY_LOG("%s", copy);
        free(copy);
    }
}

/* IOHIDEvent & private client C functions exported by IOKit.framework */
typedef struct IOHIDEvent *IOHIDEventRef;
extern IOHIDEventType IOHIDEventGetType(IOHIDEventRef event);
extern uint32_t IOHIDEventGetEventFlags(IOHIDEventRef event);
extern uint64_t IOHIDEventGetSenderID(IOHIDEventRef event);
extern CFIndex IOHIDEventGetIntegerValue(IOHIDEventRef event, IOHIDEventField key);
extern double IOHIDEventGetDoubleValue(IOHIDEventRef event, IOHIDEventField key);
extern void IOHIDEventSystemClientRegisterEventCallback(IOHIDEventSystemClientRef client,
                                                        void (*callback)(void *, void *, void *,
                                                                         void *),
                                                        void *target, void *refcon);
extern void IOHIDEventSystemClientScheduleWithRunLoop(IOHIDEventSystemClientRef client,
                                                      CFRunLoopRef runLoop,
                                                      CFStringRef runLoopMode);

#define RECV_BUFSZ 8192

/* Matches com.apple.WindowServer.plist MachServices 1:1 (com.apple.iohideventsystem
 * is owned by hidd and must not be checked in here). */
static const char *kNames[] = {
    "com.apple.windowserver",
    "com.apple.windowserver.active",
    "com.apple.windowserver.watchdog",
    "com.apple.CARenderServer",
    "com.apple.CoreDisplay.master",
    "com.apple.CoreDisplay.Notification",
    "com.apple.backboard.hid-services.xpc",
    "com.apple.SpatialConnect.host",
    "com.apple.VirtualDisplay",
};
#define N_NAMES (sizeof(kNames) / sizeof(kNames[0]))

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static char g_uuid[37];
static uint32_t g_counter;
static uint32_t g_seq;

/* Window lifecycle state (W6).  Message ids and body layouts are the host
 * facts recorded in Docs/arm64/W6.md; a connection's windows die with it. */
#define MAX_WIN 64
struct sconn;

/* Window hit-test parts */
#define WM_PART_CONTENT 0
#define WM_PART_TITLEBAR 1
#define WM_PART_CLOSE 2
#define WM_PART_MINIMIZE 3
#define WM_PART_ZOOM 4
#define WM_PART_RESIZE_L 10
#define WM_PART_RESIZE_R 11
#define WM_PART_RESIZE_T 12
#define WM_PART_RESIZE_B 13
#define WM_PART_RESIZE_TL 14
#define WM_PART_RESIZE_TR 15
#define WM_PART_RESIZE_BL 16
#define WM_PART_RESIZE_BR 17

#define WM_MIN_WIN_W 160
#define WM_MIN_WIN_H 100
#define WM_RESIZE_EDGE 6
#define WM_RESIZE_CORNER 12

struct swin {
    int used;
    uint32_t wid;
    mach_port_t port; /* server receive right, send right moved out */
    struct sconn *conn;
    int x, y, w, h;
    int saved_x, saved_y, saved_w, saved_h;
    int32_t min_w, min_h, max_w, max_h;
    int has_input_rect;
    int32_t input_x, input_y, input_w, input_h;
    int onscreen;
    int hidden_by_app; /* onscreen window cleared by ShowHideProcess(false) */
    int level;
    int sublevel;
    uint64_t z_order;
    float alpha;
    int opaque;
    int titled;
    int closed_by_wm;
    int minimized;
    int zoomed;
    int live_resizing;
    /* GitHub #149: 1:1 stale-surface resize blit stays latched from the start
     * of a live resize until the first new-size surface arrives, including
     * after mouse-up so the fixed anchor edge is preserved. */
    int resize_blit_latched;
    int resize_blit_part;
    int32_t resize_scale_num_w;
    int32_t resize_scale_den_w;
    int32_t resize_scale_num_h;
    int32_t resize_scale_den_h;
    uint32_t resize_seq;
    int64_t resize_pin_until_ns;
    int menubar_extra;
    int ignores_mouse_events;
    int32_t backdrop_material;
    int32_t backdrop_appearance;
    float backdrop_blur_radius;
    float backdrop_corner_radius;
    float backdrop_tint_opacity;
    int shadow_custom;
    float shadow_std_dev;
    float shadow_density;
    int32_t shadow_offset_x;
    int32_t shadow_offset_y;
    int32_t shadow_flags;
    int accepts_drag;
    int32_t event_mask;
    int32_t window_type;
    uint32_t content_rev; /* bumps when the backing surface content changes */
    char title[CA_TITLE_MAX];
    IOSurfaceRef surface;      /* client IOSurface backing store (retained) */
    IOSurfaceRef prev_surface; /* cached same-size swap partner (avoids remap churn) */
    int64_t prev_surface_ns;   /* monotonic timestamp when prev_surface was last swapped */
};

struct sconn {
    mach_port_t port[2];
    mach_port_t client[2]; /* send rights to the client's 40202 ports */
    mach_port_t drag_port; /* send right to client's async drag event port (P8-DSK-1) */
    struct sconn *next;    /* live connection list (event delivery) */
    pid_t pid;
    char app_name[CA_TITLE_MAX];
    char menu_items[CA_MENU_ITEMS_MAX];
    uint32_t owner_id;
    uint32_t pidversion;
    int app_registered;
    int app_hidden; /* process-wide ShowHideProcess state */
    uint32_t hidden_focus_wid;
    uint32_t hidden_key_wid;
    int32_t activation_policy; /* -1 until AppKit reports an explicit policy */
    sl_app_registration_t app_reg;
    sl_notify_interests_t conn_notify;
    sl_notify_interests_t proc_notify;
    int dead;
    int refcnt;            /* protected by g_wlock */
    int cursor_hide_count; /* per-client hides; cleared when the client exits */
    int cursor_obscured;
};

static struct sconn *g_conns;
static uint32_t g_next_owner_id = 1;
static sl_cursor_registry_t g_cursor_reg;
static sl_transition_registry_t g_transitions;
static sl_conn_props_t g_conn_props;
static sl_tap_registry_t g_taps;
static uint64_t g_display_seed = 13;
static sl_hotkey_registry_t g_hotkeys;
static sl_space_registry_t g_spaces;

struct cleanup_arg {
    struct sconn *conn;
    mach_port_t notify;
};

static void *cleanup_thread_main(void *arg);

#define MAX_SURF 1024

struct ssurf {
    int used;
    uint32_t sid;
    uint32_t wid;
    int32_t kind;
    uint32_t a;
    uint32_t b;
    uint32_t tag;
};

typedef struct kf_entry {
    int32_t theft_id;
    uint32_t options;
    struct kf_entry *next;
} kf_entry_t;

typedef struct kf_node {
    uint32_t conn_id;
    pid_t pid;
    struct kf_entry *entries;
    struct kf_node *next;
} kf_node_t;

static struct swin g_wins[MAX_WIN];
static struct ssurf g_surfs[MAX_SURF];
static uint32_t g_next_surface_id = 1;
static kf_node_t *g_kf_head = NULL;
static int32_t g_kf_next_id = 0x64;
static uint32_t g_next_wid = 0x100;
static uint64_t g_next_z = 1;
static pthread_mutex_t g_wlock = PTHREAD_MUTEX_INITIALIZER;

/* Window manager & live pointer state (protected by g_wlock) */
static int32_t g_cursor_x = (int32_t)(CA_DEFAULT_DISP_WIDTH / 2);
static int32_t g_cursor_y = (int32_t)(CA_DEFAULT_DISP_HEIGHT / 2);
static int g_cursor_initialized = 0;
static uint32_t g_cursor_btn = 0;
static uint32_t g_pointer_associated = 1;
static struct sconn *g_pointer_disassoc_conn = NULL;
static uint32_t g_pointer_disassoc_focus_wid = 0;
static int32_t g_pointer_delta_x = 0;
static int32_t g_pointer_delta_y = 0;
static int g_abs_has_last = 0;
static int32_t g_abs_last_x = 0;
static int32_t g_abs_last_y = 0;

/* Published hardware input snapshot for lock-free poll queries.  HID updates
 * publish through a seqlock while holding g_wlock; query threads read without
 * taking a lock on the HID input path.  Buttons use HID/CGMouseButton bits;
 * keys are a 128-bit bitset indexed by macOS virtual keycode (kVK). */
static uint32_t g_input_seq = 0;
static uint32_t g_input_buttons = 0;
static uint64_t g_input_flags = 0;
static uint64_t g_input_keys[2];
/* Published shield/login gate: while restricted only the shield owner pid
 * sees the real snapshot; everyone else reads zeros.  The real state stays
 * in g_sender_btns so a key held across unlock is still reported. */
static uint32_t g_input_restricted = 1;
static int32_t g_input_owner_pid = 0;
/* Pointer position, last motion delta (backing pixels) and association share
 * the same seqlock as the button/key snapshot, so every fast read returns one
 * consistent server state without taking g_wlock. */
static int32_t g_input_cursor_x = (int32_t)(CA_DEFAULT_DISP_WIDTH / 2);
static int32_t g_input_cursor_y = (int32_t)(CA_DEFAULT_DISP_HEIGHT / 2);
static int32_t g_input_delta_x = 0;
static int32_t g_input_delta_y = 0;
static uint32_t g_input_pointer_associated = 1;

static void sls_input_read_published(uint32_t *buttons, uint64_t *flags, uint64_t keys[2],
                                     uint32_t *restricted, int32_t *owner_pid, int32_t *cursor_x,
                                     int32_t *cursor_y, int32_t *delta_x, int32_t *delta_y,
                                     uint32_t *associated) {
    for (;;) {
        uint32_t s1 = __atomic_load_n(&g_input_seq, __ATOMIC_ACQUIRE);
        if ((s1 & 1u) != 0u)
            continue;
        uint32_t b = __atomic_load_n(&g_input_buttons, __ATOMIC_RELAXED);
        uint64_t f = __atomic_load_n(&g_input_flags, __ATOMIC_RELAXED);
        uint64_t k0 = __atomic_load_n(&g_input_keys[0], __ATOMIC_RELAXED);
        uint64_t k1 = __atomic_load_n(&g_input_keys[1], __ATOMIC_RELAXED);
        uint32_t r = __atomic_load_n(&g_input_restricted, __ATOMIC_RELAXED);
        int32_t o = __atomic_load_n(&g_input_owner_pid, __ATOMIC_RELAXED);
        int32_t cx = __atomic_load_n(&g_input_cursor_x, __ATOMIC_RELAXED);
        int32_t cy = __atomic_load_n(&g_input_cursor_y, __ATOMIC_RELAXED);
        int32_t dx = __atomic_load_n(&g_input_delta_x, __ATOMIC_RELAXED);
        int32_t dy = __atomic_load_n(&g_input_delta_y, __ATOMIC_RELAXED);
        uint32_t assoc = __atomic_load_n(&g_input_pointer_associated, __ATOMIC_RELAXED);
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        uint32_t s2 = __atomic_load_n(&g_input_seq, __ATOMIC_RELAXED);
        if (s1 == s2) {
            if (buttons != NULL)
                *buttons = b;
            if (flags != NULL)
                *flags = f;
            if (keys != NULL) {
                keys[0] = k0;
                keys[1] = k1;
            }
            if (restricted != NULL)
                *restricted = r;
            if (owner_pid != NULL)
                *owner_pid = o;
            if (cursor_x != NULL)
                *cursor_x = cx;
            if (cursor_y != NULL)
                *cursor_y = cy;
            if (delta_x != NULL)
                *delta_x = dx;
            if (delta_y != NULL)
                *delta_y = dy;
            if (associated != NULL)
                *associated = assoc;
            return;
        }
    }
}

static sls_ptr_transition_queue_t g_ptr_transitions;
static int g_cursor_visible = 1;
static int g_cursor_hide_count = 0;
static int g_cursor_obscured = 0;
static float g_cursor_scale = 1.0f;
static uint8_t g_cursor_bitmap[CA_CURSOR_MAX * CA_CURSOR_MAX * 4];
static int g_cursor_bw = 0;
static int g_cursor_bh = 0;
static int g_cursor_hx = 0;
static int g_cursor_hy = 0;
static uint32_t g_focused_wid = 0;
static uint32_t g_key_wid = 0;
/* P2-LIVE-63: deduplicated focus-change notifyd publisher.
 * Lock order is strictly g_focus_pub_lock -> g_wlock (never reverse). */
static ca_focus_notify_state_t g_focus_notify_state;
static pthread_mutex_t g_focus_pub_lock = PTHREAD_MUTEX_INITIALIZER;
static int g_focus_notify_token = NOTIFY_TOKEN_INVALID;

static uint32_t sls_focus_read_latest_wid(void *ctx) {
    (void)ctx;
    pthread_mutex_lock(&g_wlock);
    uint32_t wid = g_focused_wid;
    pthread_mutex_unlock(&g_wlock);
    return wid;
}

static int sls_focus_ensure_token(void *ctx, int *tok_io) {
    (void)ctx;
    int tok = NOTIFY_TOKEN_INVALID;
    if (notify_register_check(CA_FOCUS_CHANGED_NOTIFY_NAME, &tok) != NOTIFY_STATUS_OK ||
        tok == NOTIFY_TOKEN_INVALID)
        return -1;
    *tok_io = tok;
    return 0;
}

static int sls_focus_set_state(void *ctx, int tok, uint64_t state) {
    (void)ctx;
    return (notify_set_state(tok, state) == NOTIFY_STATUS_OK) ? 0 : -1;
}

static int sls_focus_post(void *ctx) {
    (void)ctx;
    return (notify_post(CA_FOCUS_CHANGED_NOTIFY_NAME) == NOTIFY_STATUS_OK) ? 0 : -1;
}

static void sls_focus_cancel_token(void *ctx, int tok) {
    (void)ctx;
    (void)notify_cancel(tok);
}

static int sls_focus_notify_needed_locked(void) {
    return ca_focus_notify_should_publish(&g_focus_notify_state, g_focused_wid);
}

static const ca_focus_notify_ops_t k_sls_focus_notify_ops = {
    .read_latest_wid = sls_focus_read_latest_wid,
    .ensure_token = sls_focus_ensure_token,
    .set_state = sls_focus_set_state,
    .post = sls_focus_post,
    .cancel_token = sls_focus_cancel_token,
};

static struct swin *wm_active_shield_locked(void);
static void sls_input_publish_locked(void);
static void sls_input_restriction_locked(uint32_t *restricted, int32_t *owner_pid);
static void sls_menubar_state_notify_publish(void);
static int sls_pointer_warp_points(float x, float y);
static void sls_pointer_set_associated(int associated, struct sconn *conn, pid_t sender_pid);
static void sls_pointer_fill_rep(ca_msg_desktop_ctrl_rep_t *rep, pid_t sender_pid, int fill_input);
static int sls_pointer_reassociate_locked(void);
static int sls_pointer_reassociate_if_unfocused_locked(void);
static void sls_pointer_note_focus_locked(void);

static void sls_focus_notify_publish(void) {
    int changed = 0;
    pthread_mutex_lock(&g_focus_pub_lock);
    uint64_t before = __atomic_load_n(&g_focus_notify_state.published_packed, __ATOMIC_ACQUIRE);
    if (ca_focus_notify_sync(&g_focus_notify_state, &g_focus_notify_token, NOTIFY_TOKEN_INVALID,
                             &k_sls_focus_notify_ops, NULL) == 0) {
        uint64_t after = __atomic_load_n(&g_focus_notify_state.published_packed, __ATOMIC_ACQUIRE);
        if ((after >> 32) != 0ULL && after != before)
            changed = 1;
    }
    pthread_mutex_unlock(&g_focus_pub_lock);
    if (changed)
        sls_menubar_state_notify_publish();
}

/* Lock-shield state notifyd publisher (1 = locked, 0 = unlocked).
 * Lock order is strictly g_shield_pub_lock -> g_wlock (never reverse). */
static ca_focus_notify_state_t g_shield_notify_state;
static pthread_mutex_t g_shield_pub_lock = PTHREAD_MUTEX_INITIALIZER;
static int g_shield_notify_token = NOTIFY_TOKEN_INVALID;

static uint32_t sls_shield_read_latest_state(void *ctx) {
    (void)ctx;
    pthread_mutex_lock(&g_wlock);
    uint32_t locked = (wm_active_shield_locked() != NULL) ? 1u : 0u;
    pthread_mutex_unlock(&g_wlock);
    return locked;
}

static int sls_shield_ensure_token(void *ctx, int *tok_io) {
    (void)ctx;
    int tok = NOTIFY_TOKEN_INVALID;
    if (notify_register_check(CA_SHIELD_STATE_NOTIFY_NAME, &tok) != NOTIFY_STATUS_OK ||
        tok == NOTIFY_TOKEN_INVALID)
        return -1;
    *tok_io = tok;
    return 0;
}

static int sls_shield_set_state(void *ctx, int tok, uint64_t state) {
    (void)ctx;
    return (notify_set_state(tok, state) == NOTIFY_STATUS_OK) ? 0 : -1;
}

static int sls_shield_post(void *ctx) {
    (void)ctx;
    return (notify_post(CA_SHIELD_STATE_NOTIFY_NAME) == NOTIFY_STATUS_OK) ? 0 : -1;
}

static void sls_shield_cancel_token(void *ctx, int tok) {
    (void)ctx;
    (void)notify_cancel(tok);
}

static int sls_shield_notify_needed_locked(void) {
    uint32_t locked = (wm_active_shield_locked() != NULL) ? 1u : 0u;
    uint32_t restricted = 0;
    int32_t owner_pid = 0;
    sls_input_restriction_locked(&restricted, &owner_pid);
    if (__atomic_load_n(&g_input_restricted, __ATOMIC_RELAXED) != restricted ||
        __atomic_load_n(&g_input_owner_pid, __ATOMIC_RELAXED) != owner_pid)
        sls_input_publish_locked();
    return ca_focus_notify_should_publish(&g_shield_notify_state, locked);
}

static const ca_focus_notify_ops_t k_sls_shield_notify_ops = {
    .read_latest_wid = sls_shield_read_latest_state,
    .ensure_token = sls_shield_ensure_token,
    .set_state = sls_shield_set_state,
    .post = sls_shield_post,
    .cancel_token = sls_shield_cancel_token,
};

static void sls_shield_notify_publish(void) {
    pthread_mutex_lock(&g_shield_pub_lock);
    (void)ca_focus_notify_sync(&g_shield_notify_state, &g_shield_notify_token, NOTIFY_TOKEN_INVALID,
                               &k_sls_shield_notify_ops, NULL);
    pthread_mutex_unlock(&g_shield_pub_lock);
}

/* Modal input grab state for menus/popovers (protected by g_wlock).
 * Dismissal notifications are published strictly outside g_wlock. */
static sls_modal_grab_t g_modal_grab;
static struct sconn *g_modal_grab_conn = NULL;
static pthread_mutex_t g_modal_grab_pub_lock = PTHREAD_MUTEX_INITIALIZER;
static int g_modal_grab_notify_token = NOTIFY_TOKEN_INVALID;

static void sls_modal_grab_notify_dismissed(uint32_t wid, uint32_t reason) {
    if (wid == 0u || reason == CA_GRAB_DISMISS_NONE)
        return;
    pthread_mutex_lock(&g_modal_grab_pub_lock);
    if (g_modal_grab_notify_token == NOTIFY_TOKEN_INVALID) {
        int tok = NOTIFY_TOKEN_INVALID;
        if (notify_register_check(CA_INPUT_GRAB_DISMISSED_NOTIFY_NAME, &tok) == NOTIFY_STATUS_OK &&
            tok != NOTIFY_TOKEN_INVALID) {
            g_modal_grab_notify_token = tok;
        }
    }
    if (g_modal_grab_notify_token != NOTIFY_TOKEN_INVALID) {
        uint64_t state = CA_GRAB_DISMISS_PACK(reason, wid);
        if (notify_set_state(g_modal_grab_notify_token, state) != NOTIFY_STATUS_OK) {
            (void)notify_cancel(g_modal_grab_notify_token);
            g_modal_grab_notify_token = NOTIFY_TOKEN_INVALID;
        } else {
            (void)notify_post(CA_INPUT_GRAB_DISMISSED_NOTIFY_NAME);
        }
    }
    pthread_mutex_unlock(&g_modal_grab_pub_lock);
}

/* Event-driven shell notifyd topic publishers (strictly outside g_wlock). */
static int sls_topic_ensure_token(const void *ctx, int *tok_io) {
    const char *topic = (const char *)ctx;
    int tok = NOTIFY_TOKEN_INVALID;
    if (topic == NULL || notify_register_check(topic, &tok) != NOTIFY_STATUS_OK ||
        tok == NOTIFY_TOKEN_INVALID)
        return -1;
    *tok_io = tok;
    return 0;
}

static int sls_topic_set_state(const void *ctx, int tok, uint64_t state) {
    (void)ctx;
    return (notify_set_state(tok, state) == NOTIFY_STATUS_OK) ? 0 : -1;
}

static int sls_topic_post(const void *ctx) {
    const char *topic = (const char *)ctx;
    return (topic != NULL && notify_post(topic) == NOTIFY_STATUS_OK) ? 0 : -1;
}

static void sls_topic_cancel_token(const void *ctx, int tok) {
    (void)ctx;
    (void)notify_cancel(tok);
}

static const sls_topic_counter_ops_t k_sls_topic_ops = {
    .ensure_token = sls_topic_ensure_token,
    .set_state = sls_topic_set_state,
    .post = sls_topic_post,
    .cancel_token = sls_topic_cancel_token,
};

static sls_topic_counter_t g_winlist_topic = {0u, NOTIFY_TOKEN_INVALID};
static pthread_mutex_t g_winlist_pub_lock = PTHREAD_MUTEX_INITIALIZER;
static sls_topic_counter_t g_dispgeom_topic = {0u, NOTIFY_TOKEN_INVALID};
static pthread_mutex_t g_dispgeom_pub_lock = PTHREAD_MUTEX_INITIALIZER;
static sls_topic_counter_t g_menubar_topic = {0u, NOTIFY_TOKEN_INVALID};
static pthread_mutex_t g_menubar_pub_lock = PTHREAD_MUTEX_INITIALIZER;

static void sls_window_list_notify_publish(void) {
    pthread_mutex_lock(&g_winlist_pub_lock);
    (void)sls_topic_counter_bump_and_publish(&g_winlist_topic, NOTIFY_TOKEN_INVALID,
                                             &k_sls_topic_ops, CA_WINDOW_LIST_NOTIFY_NAME);
    pthread_mutex_unlock(&g_winlist_pub_lock);
}

static void sls_display_geometry_notify_publish(void) {
    pthread_mutex_lock(&g_dispgeom_pub_lock);
    (void)sls_topic_counter_bump_and_publish(&g_dispgeom_topic, NOTIFY_TOKEN_INVALID,
                                             &k_sls_topic_ops, CA_DISPLAY_GEOMETRY_NOTIFY_NAME);
    pthread_mutex_unlock(&g_dispgeom_pub_lock);
}

static void sls_menubar_state_notify_publish(void) {
    pthread_mutex_lock(&g_menubar_pub_lock);
    (void)sls_topic_counter_bump_and_publish(&g_menubar_topic, NOTIFY_TOKEN_INVALID,
                                             &k_sls_topic_ops, CA_MENUBAR_STATE_NOTIFY_NAME);
    pthread_mutex_unlock(&g_menubar_pub_lock);
}
static uint32_t g_drag_wid = 0;
/* Titlebar control pressed and waiting for release. */
static uint32_t g_ctl_wid = 0;
static int g_ctl_part = 0;
/* The window under the last press, as it was then. */
static ca_win_info_t g_press_win;
static int64_t g_press_until_ns = 0;
static int32_t g_drag_off_x = 0;
static int32_t g_drag_off_y = 0;
static uint32_t g_resize_wid = 0;
static uint32_t g_grab_wid = 0;
static struct sconn *g_grab_conn = NULL;
static int g_resize_part = 0;
static int32_t g_resize_start_mx = 0;
static int32_t g_resize_start_my = 0;
static int g_resize_orig_x = 0;
static int g_resize_orig_y = 0;
static int g_resize_orig_w = 0;
static int g_resize_orig_h = 0;
static int g_session_ready = 0;
/* A fresh server starts shielded/login-safe until loginwindow sends the first
 * desktop-control message; after a restart while locked the desktop is never
 * exposed before the lock shield is rebuilt. */
static int g_login_mode = 1;
static char g_active_title_override[CA_TITLE_MAX];
static uint32_t g_hover_traffic_wid = 0;
static int g_hover_traffic_part = 0; /* 0=none, 1=close, 2=min, 3=zoom */
static uint32_t g_pressed_traffic_wid = 0;
static int g_pressed_traffic_part = 0; /* 0=none, 1=close, 2=min, 3=zoom */
static uint32_t g_harmony_theme_family = SL_HARMONY_THEME_MODERN;
static char g_harmony_theme_id[SL_HARMONY_THEME_ID_MAX] = "modern";
static uint32_t g_harmony_accent_color = SL_HARMONY_ACCENT_TEAL;
static uint32_t g_harmony_backdrop_blur = 0; /* Initialized from CoreUI theme default at startup */
static uint32_t g_harmony_reduce_motion = 0;
static uint32_t g_harmony_increase_contrast = 0;
static uint32_t g_harmony_prefs_seq = 0;
static uint32_t g_cursor_shape = CA_CURSOR_ARROW;
static uint32_t g_app_cursor_shape = CA_CURSOR_ARROW;
static struct sconn *g_app_cursor_owner_conn = NULL;
static int g_dark_mode = 0;
static int g_dock_x = 0, g_dock_y = 0, g_dock_w = 0, g_dock_h = 0;
static int64_t g_last_resize_wake_ns = 0;
static int g_min_anim_active = 0;
static int g_min_anim_reverse = 0;
static uint32_t g_min_anim_wid = 0;
static IOSurfaceRef g_min_anim_surface = NULL;
static int64_t g_min_anim_start_ns = 0;
static int g_min_src_x = 0, g_min_src_y = 0, g_min_src_w = 0, g_min_src_h = 0;
static int g_min_dst_x = 0, g_min_dst_y = 0, g_min_dst_w = 0, g_min_dst_h = 0;
static float g_min_progress = 0.0f;
static int g_min_anim_running = 0;
static uint32_t g_shield_blocked_events = 0;
static uint32_t g_session_resets = 0;

/* Phase 8 P8-DSK-1: Cross-process drag-and-drop session state (protected by g_wlock) */
static struct {
    int active;
    uint32_t session_id;
    uint32_t source_wid;
    struct sconn *source_conn;
    uint32_t target_wid;
    struct sconn *target_conn;
    uint32_t allowed_ops;
    uint32_t accepted_op;
    int32_t x;
    int32_t y;
    int32_t img_w;
    int32_t img_h;
    int32_t hot_x;
    int32_t hot_y;
    IOSurfaceRef overlay_surface;
    char pboard_name[CA_DRAG_PBOARD_MAX];
    uint32_t events_sent;
} g_dnd;
static uint32_t g_next_drag_session_id = 1;

typedef struct dnd_pending_ev {
    mach_port_t port;
    ca_msg_drag_event_t msg;
} dnd_pending_ev_t;

static void dnd_queue_event_locked(dnd_pending_ev_t *list, int *count, int max_count,
                                   struct sconn *conn, mach_msg_id_t msg_id, uint32_t wid,
                                   int32_t x, int32_t y, uint32_t allowed_ops, uint32_t op,
                                   uint32_t accepted) {
    if (conn == NULL || conn->dead || conn->drag_port == MACH_PORT_NULL || *count >= max_count)
        return;
    mach_port_t port = conn->drag_port;
    if (mach_port_mod_refs(mach_task_self(), port, MACH_PORT_RIGHT_SEND, +1) != KERN_SUCCESS)
        return;
    dnd_pending_ev_t *ev = &list[(*count)++];
    memset(ev, 0, sizeof(*ev));
    ev->port = port;
    ev->msg.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
    ev->msg.header.msgh_size = sizeof(ev->msg);
    ev->msg.header.msgh_remote_port = port;
    ev->msg.header.msgh_local_port = MACH_PORT_NULL;
    ev->msg.header.msgh_id = msg_id;
    ev->msg.session_id = g_dnd.session_id;
    ev->msg.wid = wid;
    ev->msg.x = x;
    ev->msg.y = y;
    ev->msg.allowed_ops = allowed_ops;
    ev->msg.operation = op;
    ev->msg.accepted = accepted;
    strncpy(ev->msg.pboard_name, g_dnd.pboard_name, CA_DRAG_PBOARD_MAX - 1);
    ev->msg.pboard_name[CA_DRAG_PBOARD_MAX - 1] = '\0';
    g_dnd.events_sent++;
}

/* Strictly asynchronous (0ms timeout): never blocks the compositor loop. */
static void dnd_flush_events(dnd_pending_ev_t *list, int count) {
    for (int i = 0; i < count; i++) {
        (void)mach_msg(&list[i].msg.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(list[i].msg),
                       0, MACH_PORT_NULL, 0, MACH_PORT_NULL);
        mach_port_deallocate(mach_task_self(), list[i].port);
    }
}

static void dnd_mark_overlay_dirty_locked(void) {
    if (!g_dnd.active)
        return;
    int32_t w = g_dnd.img_w > 0 ? g_dnd.img_w : 48;
    int32_t h = g_dnd.img_h > 0 ? g_dnd.img_h : 48;
    int32_t ox = g_dnd.x - g_dnd.hot_x;
    int32_t oy = g_dnd.y - g_dnd.hot_y;
    ca_damage_mark_rect(ox - 4, oy - 4, ox + w + 4, oy + h + 4);
}

static void wm_collect_winlist_sources_locked(sls_winlist_source_t out[MAX_WIN]) {
    for (int i = 0; i < MAX_WIN; i++) {
        const struct swin *s = &g_wins[i];
        out[i] = (sls_winlist_source_t){
            .used = s->used,
            .wid = s->wid,
            .owner_id = (s->conn != NULL && !s->conn->dead) ? (uint64_t)(uintptr_t)s->conn : 0u,
            .owner_pid = (s->conn != NULL) ? (int32_t)s->conn->pid : 0,
            .x = s->x,
            .y = s->y,
            .w = s->w,
            .h = s->h,
            .has_input_rect = s->has_input_rect,
            .input_x = s->input_x,
            .input_y = s->input_y,
            .input_w = s->input_w,
            .input_h = s->input_h,
            .onscreen = s->onscreen,
            .minimized = s->minimized,
            .closed_by_wm = s->closed_by_wm,
            .menubar_extra = s->menubar_extra,
            .ignores_mouse_events = s->ignores_mouse_events,
            .has_surface = (s->surface != NULL) ? 1 : 0,
            .level = s->level,
            .titled = s->titled,
            .z_order = s->z_order,
            .title = s->title,
            .app_name = (s->conn != NULL) ? s->conn->app_name : NULL,
        };
    }
}

static void wm_winlist_snapshot_locked(sls_winlist_snapshot_t *out) {
    sls_winlist_source_t src[MAX_WIN];
    wm_collect_winlist_sources_locked(src);
    sls_winlist_snapshot_build(src, MAX_WIN, g_focused_wid, out);
}

static struct swin *dnd_hit_test_locked(int32_t x, int32_t y) {
    struct swin *best = NULL;
    for (int i = 0; i < MAX_WIN; i++) {
        struct swin *s = &g_wins[i];
        if (!s->used || !s->onscreen || s->minimized || s->closed_by_wm)
            continue;
        if (s->ignores_mouse_events)
            continue;
        if (s->conn == NULL || s->conn->dead || s->conn->drag_port == MACH_PORT_NULL)
            continue;
        if (!s->accepts_drag)
            continue;
        if (x < s->x || x >= s->x + s->w || y < s->y || y >= s->y + s->h)
            continue;
        if (!sls_window_input_rect_contains(x, y, s->x, s->y, s->has_input_rect, s->input_x,
                                            s->input_y, s->input_w, s->input_h))
            continue;
        if (best == NULL || s->level > best->level ||
            (s->level == best->level && s->z_order > best->z_order)) {
            best = s;
        }
    }
    return best;
}

static int dnd_update_position_locked(int32_t x, int32_t y, dnd_pending_ev_t *evs, int *nevs,
                                      int max_evs) {
    dnd_mark_overlay_dirty_locked();
    g_dnd.x = x;
    g_dnd.y = y;
    dnd_mark_overlay_dirty_locked();

    struct swin *hit = dnd_hit_test_locked(x, y);
    uint32_t hit_wid = hit ? hit->wid : 0;
    struct sconn *hit_conn = hit ? hit->conn : NULL;

    if (hit_wid != g_dnd.target_wid) {
        if (g_dnd.target_wid != 0 && g_dnd.target_conn != NULL) {
            dnd_queue_event_locked(evs, nevs, max_evs, g_dnd.target_conn, SLS_EVT_DRAG_LEAVE,
                                   g_dnd.target_wid, x, y, g_dnd.allowed_ops, 0, 0);
        }
        g_dnd.target_wid = hit_wid;
        g_dnd.target_conn = hit_conn;
        g_dnd.accepted_op = 0;
        if (hit_wid != 0 && hit_conn != NULL) {
            dnd_queue_event_locked(evs, nevs, max_evs, hit_conn, SLS_EVT_DRAG_ENTER, hit_wid, x, y,
                                   g_dnd.allowed_ops, 0, 0);
        }
    } else if (hit_wid != 0 && hit_conn != NULL) {
        dnd_queue_event_locked(evs, nevs, max_evs, hit_conn, SLS_EVT_DRAG_MOVE, hit_wid, x, y,
                               g_dnd.allowed_ops, g_dnd.accepted_op, 0);
    }
    return 1;
}

static IOSurfaceRef dnd_finish_locked(uint32_t accepted, uint32_t performed_op,
                                      int send_leave_to_target, dnd_pending_ev_t *evs, int *nevs,
                                      int max_evs) {
    if (!g_dnd.active)
        return NULL;
    dnd_mark_overlay_dirty_locked();
    if (send_leave_to_target && g_dnd.target_wid != 0 && g_dnd.target_conn != NULL) {
        dnd_queue_event_locked(evs, nevs, max_evs, g_dnd.target_conn, SLS_EVT_DRAG_LEAVE,
                               g_dnd.target_wid, g_dnd.x, g_dnd.y, g_dnd.allowed_ops, 0, 0);
    }
    if (g_dnd.source_conn != NULL) {
        dnd_queue_event_locked(evs, nevs, max_evs, g_dnd.source_conn, SLS_EVT_DRAG_END,
                               g_dnd.source_wid, g_dnd.x, g_dnd.y, g_dnd.allowed_ops, performed_op,
                               accepted);
    }
    IOSurfaceRef rel = g_dnd.overlay_surface;
    g_dnd.overlay_surface = NULL;
    g_dnd.active = 0;
    g_dnd.target_wid = 0;
    g_dnd.target_conn = NULL;
    g_dnd.source_wid = 0;
    g_dnd.source_conn = NULL;
    g_dnd.accepted_op = 0;
    return rel;
}

static struct swin *swin_find(uint32_t wid);
static void mark_win_dirty_locked(const struct swin *s);
static void wm_recompute_focus_locked(void);
static void mark_focus_transition_locked(uint32_t old_fwid, uint32_t new_fwid);

static int64_t sky_mono_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + (int64_t)ts.tv_nsec;
}

static void min_anim_rect_at(float t, int *ox, int *oy, int *ow, int *oh) {
    if (t < 0.0f)
        t = 0.0f;
    if (t > 1.0f)
        t = 1.0f;
    float ease = t * t * (3.0f - 2.0f * t);
    int x = g_min_src_x + (int)((float)(g_min_dst_x - g_min_src_x) * ease);
    int y = g_min_src_y + (int)((float)(g_min_dst_y - g_min_src_y) * ease);
    int w = g_min_src_w + (int)((float)(g_min_dst_w - g_min_src_w) * ease);
    int h = g_min_src_h + (int)((float)(g_min_dst_h - g_min_src_h) * ease);
    if (w < 8)
        w = 8;
    if (h < 8)
        h = 8;
    *ox = x;
    *oy = y;
    *ow = w;
    *oh = h;
}

static void release_win_surface(IOSurfaceRef surf) {
    if (surf == NULL)
        return;
    uint32_t sid = (uint32_t)IOSurfaceGetID(surf);
    if (sid != 0)
        ca_render_server_evict_surface(sid);
    CFRelease(surf);
}

#define SWIN_PREV_SURFACE_IDLE_NS (5000000000LL)  /* 5 s without swap -> release swap partner */
#define SWIN_PREV_SURFACE_SWEEP_NS (2000000000LL) /* sweep at most every 2 s */

static int64_t g_last_prev_surface_sweep_ns = 0;

/* Reap cached prev_surface swap partners for windows that have been idle or
 * offscreen/minimized. Never touches active s->surface; release_win_surface()
 * acquires g_ca_lock and evicts from the Vulkan compositor before CFRelease so
 * an in-flight composite or scanout is never disturbed. */
static void swin_reap_idle_prev_surfaces(int64_t now_ns) {
    IOSurfaceRef to_rel[MAX_WIN];
    int nrel = 0;

    pthread_mutex_lock(&g_wlock);
    if (now_ns - g_last_prev_surface_sweep_ns < SWIN_PREV_SURFACE_SWEEP_NS) {
        pthread_mutex_unlock(&g_wlock);
        return;
    }
    g_last_prev_surface_sweep_ns = now_ns;
    for (int i = 0; i < MAX_WIN && nrel < MAX_WIN; i++) {
        struct swin *w = &g_wins[i];
        if (!w->used || w->prev_surface == NULL)
            continue;
        if (w->prev_surface == w->surface)
            continue;
        int idle = (!w->onscreen || w->minimized || w->hidden_by_app ||
                    (w->prev_surface_ns > 0 &&
                     (now_ns - w->prev_surface_ns) >= SWIN_PREV_SURFACE_IDLE_NS));
        if (idle) {
            to_rel[nrel++] = w->prev_surface;
            w->prev_surface = NULL;
            w->prev_surface_ns = 0;
        }
    }
    pthread_mutex_unlock(&g_wlock);

    for (int i = 0; i < nrel; i++)
        release_win_surface(to_rel[i]);
}

static void wm_raise_app_windows_locked(struct swin *s);

/* P8-PERF-3: Vblank-driven animation stepping invoked by the compositor loop
 * ONLY when an animation is active (zero background usleep polling threads). */
int sls_step_animations_vblank(void) {
    IOSurfaceRef to_rel = NULL;
    int still_active = 0;
    pthread_mutex_lock(&g_wlock);
    if (!g_min_anim_active) {
        if (g_min_anim_surface != NULL) {
            to_rel = g_min_anim_surface;
            g_min_anim_surface = NULL;
        }
        g_min_anim_running = 0;
        pthread_mutex_unlock(&g_wlock);
        if (to_rel != NULL)
            release_win_surface(to_rel);
        return 0;
    }
    int x0, y0, w0, h0;
    min_anim_rect_at(g_min_progress, &x0, &y0, &w0, &h0);
    ca_damage_mark_rect(x0 - 4, y0 - 4, x0 + w0 + 4, y0 + h0 + 4);

    /* Target ~200ms duration; cap per-step jump at 0.24 so slow TCG
     * still guarantees >= 4 distinct intermediate animated frames. */
    float wall_t = (float)(sky_mono_ns() - g_min_anim_start_ns) / 200000000.0f;
    float next_t = wall_t;
    if (next_t < g_min_progress + 0.08f)
        next_t = g_min_progress + 0.08f;
    if (next_t > g_min_progress + 0.24f)
        next_t = g_min_progress + 0.24f;
    g_min_progress = next_t;

    if (g_min_progress >= 1.0f) {
        uint32_t rwid = g_min_anim_wid;
        int was_rev = g_min_anim_reverse;
        g_min_anim_active = 0;
        g_min_anim_running = 0;
        g_min_anim_wid = 0;
        g_min_anim_reverse = 0;
        to_rel = g_min_anim_surface;
        g_min_anim_surface = NULL;
        int pub_winlist = 0;
        if (was_rev && rwid != 0) {
            struct swin *rw = swin_find(rwid);
            if (rw != NULL && !rw->closed_by_wm) {
                sls_winlist_snapshot_t wl_before, wl_after;
                wm_winlist_snapshot_locked(&wl_before);
                uint32_t old_fw = g_focused_wid;
                rw->minimized = 0;
                rw->onscreen = 1;
                wm_raise_app_windows_locked(rw);
                wm_recompute_focus_locked();
                if (old_fw != g_focused_wid)
                    mark_focus_transition_locked(old_fw, g_focused_wid);
                wm_winlist_snapshot_locked(&wl_after);
                pub_winlist = sls_winlist_snapshot_changed(&wl_before, &wl_after);
            }
        }
        int pub_focus = sls_focus_notify_needed_locked();
        int pub_shield = sls_shield_notify_needed_locked();
        pthread_mutex_unlock(&g_wlock);
        if (pub_focus)
            sls_focus_notify_publish();
        if (pub_shield)
            sls_shield_notify_publish();
        if (pub_winlist)
            sls_window_list_notify_publish();
        if (to_rel != NULL)
            release_win_surface(to_rel);
        return 0;
    }
    int x1, y1, w1, h1;
    min_anim_rect_at(g_min_progress, &x1, &y1, &w1, &h1);
    ca_damage_mark_rect(x1 - 4, y1 - 4, x1 + w1 + 4, y1 + h1 + 4);
    still_active = 1;
    pthread_mutex_unlock(&g_wlock);
    return still_active;
}

static void start_window_anim_locked(const struct swin *w, uint32_t disp_w, uint32_t disp_h,
                                     int reverse) {
    if (w == NULL)
        return;
    if (disp_w == 0)
        disp_w = CA_DEFAULT_DISP_WIDTH;
    if (disp_h == 0)
        disp_h = CA_DEFAULT_DISP_HEIGHT;
    if (g_min_anim_active) {
        int ox, oy, ow, oh;
        min_anim_rect_at(g_min_progress, &ox, &oy, &ow, &oh);
        ca_damage_mark_rect(ox - 4, oy - 4, ox + ow + 4, oy + oh + 4);
        if (g_min_anim_reverse && g_min_anim_wid != 0 && g_min_anim_wid != w->wid) {
            struct swin *prev = swin_find(g_min_anim_wid);
            if (prev != NULL && !prev->closed_by_wm) {
                prev->minimized = 0;
                prev->onscreen = 1;
                mark_win_dirty_locked(prev);
            }
        }
    }
    if (g_min_anim_surface != NULL) {
        release_win_surface(g_min_anim_surface);
        g_min_anim_surface = NULL;
    }
    int tb_h = ca_render_server_get_titlebar_height();
    int wx = w->x;
    int wy = w->titled ? (w->y - tb_h) : w->y;
    int ww = w->w;
    int wh = w->h + (w->titled ? tb_h : 0);
    int dx, dy, dw, dh;
    if (g_dock_w > 0 && g_dock_h > 0) {
        dx = g_dock_x + g_dock_w / 2 - 24;
        dy = g_dock_y + g_dock_h / 2 - 16;
        dw = 48;
        dh = 32;
    } else {
        dx = (int)disp_w / 2 - 24;
        dy = (int)disp_h - 48;
        dw = 48;
        dh = 32;
    }
    if (!reverse) {
        g_min_src_x = wx;
        g_min_src_y = wy;
        g_min_src_w = ww;
        g_min_src_h = wh;
        g_min_dst_x = dx;
        g_min_dst_y = dy;
        g_min_dst_w = dw;
        g_min_dst_h = dh;
    } else {
        g_min_src_x = dx;
        g_min_src_y = dy;
        g_min_src_w = dw;
        g_min_src_h = dh;
        g_min_dst_x = wx;
        g_min_dst_y = wy;
        g_min_dst_w = ww;
        g_min_dst_h = wh;
    }
    g_min_anim_wid = w->wid;
    g_min_anim_reverse = reverse ? 1 : 0;
    if (w->surface != NULL)
        g_min_anim_surface = (IOSurfaceRef)CFRetain(w->surface);
    g_min_progress = 0.08f;
    g_min_anim_start_ns = sky_mono_ns();
    g_min_anim_active = 1;
    g_min_anim_running = 1;
    int ix, iy, iw, ih;
    min_anim_rect_at(g_min_progress, &ix, &iy, &iw, &ih);
    ca_damage_mark_rect(ix - 4, iy - 4, ix + iw + 4, iy + ih + 4);
    ca_damage_notify();
}

static void start_minimize_anim_locked(const struct swin *w, uint32_t disp_w, uint32_t disp_h) {
    start_window_anim_locked(w, disp_w, disp_h, 0);
}

/* Cmd+Tab application switcher state (protected by g_wlock) */
static sls_switcher_state_t g_switcher;
static struct sconn *g_switcher_conns[CA_SWITCHER_MAX_APPS];
static char g_switcher_apps[CA_SWITCHER_MAX_APPS][CA_TITLE_MAX];

static void mark_win_dirty_locked(const struct swin *s);
static void mark_focus_transition_locked(uint32_t old_fwid, uint32_t new_fwid);
static int wm_ensure_focused_topmost_locked(struct swin *s);

static pid_t extract_sender_pid(const mach_msg_header_t *h) {
    size_t off = (h->msgh_size + 3u) & ~3u;
    if (off + sizeof(mach_msg_audit_trailer_t) > RECV_BUFSZ)
        return 0;
    const mach_msg_audit_trailer_t *tr =
        (const mach_msg_audit_trailer_t *)((const unsigned char *)h + off);
    if (tr->msgh_trailer_type == MACH_MSG_TRAILER_FORMAT_0 &&
        tr->msgh_trailer_size >= sizeof(mach_msg_audit_trailer_t)) {
        return (pid_t)tr->msgh_audit.val[5];
    }
    return 0;
}

static uint32_t extract_sender_pidversion(const mach_msg_header_t *h) {
    size_t off = (h->msgh_size + 3u) & ~3u;
    if (off + sizeof(mach_msg_audit_trailer_t) > RECV_BUFSZ)
        return 0;
    const mach_msg_audit_trailer_t *tr =
        (const mach_msg_audit_trailer_t *)((const unsigned char *)h + off);
    if (tr->msgh_trailer_type == MACH_MSG_TRAILER_FORMAT_0 &&
        tr->msgh_trailer_size >= sizeof(mach_msg_audit_trailer_t)) {
        return tr->msgh_audit.val[7];
    }
    return 0;
}

static void resolve_conn_identity_locked(struct sconn *c, pid_t pid, uint32_t pidversion) {
    if (c == NULL)
        return;
    c->pidversion = pidversion;
    if (pid <= 0)
        return;
    c->pid = pid;
    /* A process that already has a connection carries the process-wide
     * ShowHideProcess state; new connections join that same state. */
    for (struct sconn *o = g_conns; o != NULL; o = o->next) {
        if (o != c && !o->dead && o->pid == pid) {
            if (o->app_hidden)
                c->app_hidden = 1;
            break;
        }
    }
    if (c->app_name[0] == '\0') {
        char name[CA_TITLE_MAX];
        memset(name, 0, sizeof(name));
        if (proc_name(pid, name, (uint32_t)sizeof(name)) > 0 && name[0] != '\0') {
            strncpy(c->app_name, name, CA_TITLE_MAX - 1);
            c->app_name[CA_TITLE_MAX - 1] = '\0';
        }
    }
}

static void wm_mark_switcher_dirty_locked(void) {
    uint32_t dw = 0, dh = 0;
    float scale = 1.0f;
    ca_render_server_get_display_metrics(NULL, &dw, &dh, &scale);
    if (dw == 0)
        dw = CA_DEFAULT_DISP_WIDTH;
    if (dh == 0)
        dh = CA_DEFAULT_DISP_HEIGHT;
    if (scale < 1.0f)
        scale = 1.0f;
    int32_t mb_h = ca_render_server_get_menubar_height();
    sls_switcher_hud_layout_t hud;
    sls_switcher_compute_layout(dw, dh, mb_h, g_switcher.count > 0 ? g_switcher.count : 1, scale,
                                &hud);
    ca_damage_mark_rect(0, hud.dirty_y0, (int32_t)dw, hud.dirty_y1);
}

static void wm_collect_switcher_apps_locked(void) {
    struct sconn *conns[CA_SWITCHER_MAX_APPS];
    uint64_t best_z[CA_SWITCHER_MAX_APPS];
    char names[CA_SWITCHER_MAX_APPS][CA_TITLE_MAX];
    int count = 0;
    int32_t mb_h = ca_render_server_get_menubar_height();

    for (int i = 0; i < MAX_WIN; i++) {
        struct swin *w = &g_wins[i];
        if (!w->used || w->closed_by_wm || w->menubar_extra || w->level >= 20)
            continue;
        if (w->conn == NULL || w->conn->dead)
            continue;
        if (!w->onscreen && !w->minimized)
            continue;
        if (w->surface == NULL && !w->minimized)
            continue;
        if (!w->titled && w->y <= 0 && w->h > 0 && w->h <= mb_h + 4)
            continue;
        uint64_t z = (w->wid == g_focused_wid) ? UINT64_MAX : w->z_order;
        int idx = -1;
        for (int j = 0; j < count; j++) {
            if (conns[j] == w->conn) {
                idx = j;
                break;
            }
        }
        if (idx >= 0) {
            if (z > best_z[idx]) {
                best_z[idx] = z;
                if (names[idx][0] == '\0' && w->title[0] != '\0')
                    strncpy(names[idx], w->title, CA_TITLE_MAX - 1);
            }
        } else if (count < CA_SWITCHER_MAX_APPS) {
            conns[count] = w->conn;
            best_z[count] = z;
            memset(names[count], 0, CA_TITLE_MAX);
            if (w->conn->app_name[0] != '\0')
                strncpy(names[count], w->conn->app_name, CA_TITLE_MAX - 1);
            else if (w->title[0] != '\0')
                strncpy(names[count], w->title, CA_TITLE_MAX - 1);
            else
                snprintf(names[count], CA_TITLE_MAX, "App %u", w->wid);
            count++;
        }
    }
    for (int i = 1; i < count; i++) {
        struct sconn *kc = conns[i];
        uint64_t kz = best_z[i];
        char kn[CA_TITLE_MAX];
        memcpy(kn, names[i], CA_TITLE_MAX);
        int j = i;
        while (j > 0 && best_z[j - 1] < kz) {
            conns[j] = conns[j - 1];
            best_z[j] = best_z[j - 1];
            memcpy(names[j], names[j - 1], CA_TITLE_MAX);
            j--;
        }
        conns[j] = kc;
        best_z[j] = kz;
        memcpy(names[j], kn, CA_TITLE_MAX);
    }
    g_switcher.count = count;
    for (int i = 0; i < count; i++) {
        g_switcher_conns[i] = conns[i];
        memcpy(g_switcher_apps[i], names[i], CA_TITLE_MAX);
    }
}

static void wm_note_focus_key_locked(struct swin *w) {
    if (w != NULL && !sl_focus_order_is_helper(w->wid, g_key_wid, w->titled, w->level))
        g_key_wid = w->wid;
}

static struct sconn *wm_commit_switcher_locked(int require_active) {
    if (require_active && !g_switcher.active)
        return NULL;
    g_switcher.active = 0;
    wm_mark_switcher_dirty_locked();
    if (g_switcher.count <= 0 || g_switcher.selected < 0 || g_switcher.selected >= g_switcher.count)
        return NULL;
    struct sconn *target_conn = g_switcher_conns[g_switcher.selected];
    struct swin *best = NULL;
    for (int i = 0; i < MAX_WIN; i++) {
        struct swin *w = &g_wins[i];
        if (!w->used || w->closed_by_wm || w->menubar_extra || w->level >= 20 ||
            w->conn != target_conn)
            continue;
        if (!w->titled && w->y <= 0 && w->h > 0 &&
            w->h <= ca_render_server_get_menubar_height() + 4)
            continue;
        if (best == NULL || (w->titled && !best->titled) ||
            (w->titled == best->titled && w->z_order > best->z_order))
            best = w;
    }
    if (best == NULL)
        return NULL;
    uint32_t old_fwid = g_focused_wid;
    best->minimized = 0;
    best->onscreen = 1;
    wm_raise_app_windows_locked(best);
    g_focused_wid = best->wid;
    g_key_wid = best->wid;
    sls_pointer_note_focus_locked();
    mark_focus_transition_locked(old_fwid, g_focused_wid);
    fprintf(stderr, "W7SKY wm cmd-tab commit wid=%u app=%s\n", best->wid,
            g_switcher_apps[g_switcher.selected]);
    return best->conn;
}

static void sls_arm_resize_blit_for_shape_locked(struct swin *s, int32_t nw, int32_t nh);
static void wm_toggle_zoom_locked(struct swin *w, uint32_t disp_w, uint32_t disp_h) {
    if (w == NULL)
        return;
    if (disp_w == 0)
        disp_w = CA_DEFAULT_DISP_WIDTH;
    if (disp_h == 0)
        disp_h = CA_DEFAULT_DISP_HEIGHT;
    mark_win_dirty_locked(w);
    if (!w->zoomed) {
        w->saved_x = w->x;
        w->saved_y = w->y;
        w->saved_w = w->w;
        w->saved_h = w->h;
        int vis_x = 0;
        int vis_y = ca_render_server_get_menubar_height();
        int vis_r = (int)disp_w;
        int vis_b = (int)disp_h;
        if (g_dock_w > 0 && g_dock_h > 0) {
            if (g_dock_y > (int)disp_h / 2) {
                if (g_dock_y < vis_b)
                    vis_b = g_dock_y;
            } else if (g_dock_x <= 4 && g_dock_w < (int)disp_w / 2) {
                if (g_dock_x + g_dock_w > vis_x)
                    vis_x = g_dock_x + g_dock_w;
            } else if (g_dock_x > (int)disp_w / 2) {
                if (g_dock_x < vis_r)
                    vis_r = g_dock_x;
            }
        }
        int top_y = vis_y + (w->titled ? ca_render_server_get_titlebar_height() : 0);
        int32_t zw = vis_r - vis_x;
        int32_t zh = vis_b - top_y;
        sls_clamp_win_size(&zw, &zh, w->min_w, w->min_h, w->max_w, w->max_h);
        sls_arm_resize_blit_for_shape_locked(w, zw, zh);
        w->x = vis_x;
        w->y = top_y;
        w->w = zw;
        w->h = zh;
        w->zoomed = 1;
    } else {
        int32_t uw = w->saved_w;
        int32_t uh = w->saved_h;
        sls_clamp_win_size(&uw, &uh, w->min_w, w->min_h, w->max_w, w->max_h);
        sls_arm_resize_blit_for_shape_locked(w, uw, uh);
        w->x = w->saved_x;
        w->y = w->saved_y;
        w->w = uw;
        w->h = uh;
        w->zoomed = 0;
    }
    w->resize_seq++;
    wm_raise_app_windows_locked(w);
    if (!w->menubar_extra && w->level < 20 && wm_active_shield_locked() == NULL) {
        g_focused_wid = w->wid;
        wm_note_focus_key_locked(w);
    }
    fprintf(stderr, "W7SKY wm zoom wid=%u zoomed=%d rect=(%d,%d,%d,%d)\n", w->wid, w->zoomed, w->x,
            w->y, w->w, w->h);
}

/* GitHub #149: AppKit-driven/frame-programmatic resizes (not only pointer
 * drags) must not stretch the previous backing surface across the new frame
 * before the client publishes a matching surface.  Latch the original
 * surface-to-frame scale and anchor the stale surface at the top-left. */
static void sls_arm_resize_blit_for_shape_locked(struct swin *s, int32_t nw, int32_t nh) {
    if (s == NULL || s->surface == NULL || nw <= 0 || nh <= 0)
        return;
    if (s->w == nw && s->h == nh)
        return;
    int32_t sw = (int32_t)IOSurfaceGetWidth(s->surface);
    int32_t sh = (int32_t)IOSurfaceGetHeight(s->surface);
    if (sw <= 0 || sh <= 0)
        return;
    if (sw == nw && sh == nh) {
        s->resize_blit_latched = 0;
        return;
    }
    if (s->resize_blit_latched)
        return;
    s->resize_blit_latched = 1;
    s->resize_blit_part = 0;
    s->resize_scale_num_w = s->w > 0 ? s->w : 1;
    s->resize_scale_den_w = sw;
    s->resize_scale_num_h = s->h > 0 ? s->h : 1;
    s->resize_scale_den_h = sh;
}

static struct swin *swin_find(uint32_t wid);
static void deliver_event_target(struct sconn *target);

static void sconn_retain(struct sconn *c) {
    if (c == NULL)
        return;
    pthread_mutex_lock(&g_wlock);
    c->refcnt++;
    pthread_mutex_unlock(&g_wlock);
}

static void sconn_release(struct sconn *c) {
    if (c == NULL)
        return;
    int do_free = 0;
    pthread_mutex_lock(&g_wlock);
    if (c->refcnt > 0 && --c->refcnt == 0)
        do_free = 1;
    pthread_mutex_unlock(&g_wlock);
    if (do_free)
        free(c);
}

static int resolve_win_shadow_locked(const struct swin *s, int focused, sl_shadow_params_t *out) {
    int has_backdrop = s->backdrop_material > SL_BACKDROP_MATERIAL_NONE &&
                       s->backdrop_material <= SL_BACKDROP_MATERIAL_MAX;
    return sl_shadow_resolve_window(focused, s->titled, s->opaque, has_backdrop, s->shadow_custom,
                                    s->shadow_std_dev, s->shadow_density, s->shadow_offset_x,
                                    s->shadow_offset_y, s->shadow_flags, out);
}

static void mark_win_dirty_params_locked(const struct swin *s, const sl_shadow_params_t *sh) {
    ca_dirty_rect_t r;
    ca_window_visual_bounds_shadow(s->x, s->y, s->w, s->h, s->titled, sh, &r);
    ca_damage_mark_rect(r.x0, r.y0, r.x1, r.y1);
}

static void mark_win_shadow_dirty_locked(const struct swin *s) {
    if (s == NULL)
        return;
    sl_shadow_params_t sh;
    int has_shadow = resolve_win_shadow_locked(s, s->wid == g_focused_wid, &sh);
    mark_win_dirty_params_locked(s, has_shadow ? &sh : NULL);
}

static int win_has_shadow_locked(const struct swin *s) {
    if (s == NULL)
        return 0;
    sl_shadow_params_t sh;
    return resolve_win_shadow_locked(s, s->wid == g_focused_wid, &sh);
}

static void mark_win_dirty_locked(const struct swin *s) {
    if (s == NULL)
        return;
    mark_win_shadow_dirty_locked(s);
}

/* Damage only the window frame (titlebar + content area) when the server-
 * rendered chrome/backdrop tint changes but the outer drop shadow does not. */
static void mark_win_frame_dirty_locked(const struct swin *s) {
    if (s == NULL || !s->onscreen || s->surface == NULL)
        return;
    int32_t tb = s->titled ? ca_render_server_get_titlebar_height() : 0;
    int32_t fx = s->x;
    int32_t fy = s->y - tb;
    int32_t fw = s->w;
    int32_t fh = s->h + tb;
    if (fw > 0 && fh > 0)
        ca_damage_mark_rect(fx, fy, fx + fw, fy + fh);
}

/* Corner-radius changes only alter the rounded corner arcs and the shadow
 * support around the four window corners.  Invalidate four corner boxes
 * instead of the whole shadow bounds / full-width bands so a Modern/Classic
 * switch doesn't repaint the window interior or wallpaper (#149). */
static void mark_win_shadow_corners_dirty_locked(const struct swin *s) {
    if (s == NULL || !s->onscreen || s->surface == NULL)
        return;
    sl_shadow_params_t sh;
    int has_shadow = resolve_win_shadow_locked(s, s->wid == g_focused_wid, &sh);
    ca_dirty_rect_t r;
    ca_window_visual_bounds_shadow(s->x, s->y, s->w, s->h, s->titled, has_shadow ? &sh : NULL, &r);
    if (r.x1 <= r.x0 || r.y1 <= r.y0)
        return;
    int32_t tb = s->titled ? ca_render_server_get_titlebar_height() : 0;
    int32_t fx = s->x;
    int32_t fy = s->y - tb;
    int32_t fw = s->w;
    int32_t fh = s->h + tb;
    int32_t inner = 48; /* rounded arc + inner/outer rim at 2x */
    int32_t lx = fx + inner;
    int32_t rx = fx + fw - inner;
    int32_t ty = fy + inner;
    int32_t by = fy + fh - inner;
    if (lx > r.x1)
        lx = r.x1;
    if (rx < r.x0)
        rx = r.x0;
    if (ty > r.y1)
        ty = r.y1;
    if (by < r.y0)
        by = r.y0;
    ca_damage_mark_rect(r.x0, r.y0, lx, ty);
    ca_damage_mark_rect(rx, r.y0, r.x1, ty);
    ca_damage_mark_rect(r.x0, by, lx, r.y1);
    ca_damage_mark_rect(rx, by, r.x1, r.y1);
}

/* P1-LIVE-67: Atomically damage the union of old and new visual bounds (including
 * titlebar + shadow margins) after updating window geometry, preventing the 60 Hz
 * compositor from draining only the old rect between two separate damage calls.
 * Live drags keep the shadow visible and damage both old and new shadow bounds. */
static void mark_win_move_dirty_locked(const struct swin *s, int32_t old_x, int32_t old_y,
                                       int32_t old_w, int32_t old_h) {
    if (s == NULL)
        return;
    sl_shadow_params_t sh;
    int has_shadow = 0;
    if (win_has_shadow_locked(s))
        has_shadow = resolve_win_shadow_locked(s, s->wid == g_focused_wid, &sh);
    ca_dirty_rect_t old_r, new_r;
    ca_window_visual_bounds_shadow(old_x, old_y, old_w, old_h, s->titled, has_shadow ? &sh : NULL,
                                   &old_r);
    ca_window_visual_bounds_shadow(s->x, s->y, s->w, s->h, s->titled, has_shadow ? &sh : NULL,
                                   &new_r);
    int32_t ux0 = (old_r.x0 < new_r.x0) ? old_r.x0 : new_r.x0;
    int32_t uy0 = (old_r.y0 < new_r.y0) ? old_r.y0 : new_r.y0;
    int32_t ux1 = (old_r.x1 > new_r.x1) ? old_r.x1 : new_r.x1;
    int32_t uy1 = (old_r.y1 > new_r.y1) ? old_r.y1 : new_r.y1;
    ca_damage_mark_rect(ux0, uy0, ux1, uy1);
}

/* P1-LIVE-67 Slice 4: Content-only damage for backing IOSurface flushes/swaps
 * that do not alter window geometry, focus, titlebar, or exterior drop shadow. */
static void mark_win_content_dirty_locked(const struct swin *s) {
    if (s == NULL || s->w <= 0 || s->h <= 0)
        return;
    ca_damage_mark_rect(s->x, s->y, s->x + s->w, s->y + s->h);
}

static int win_uses_content_alpha_shape_locked(const struct swin *s) {
    int has_backdrop = s->backdrop_material > SL_BACKDROP_MATERIAL_NONE &&
                       s->backdrop_material <= SL_BACKDROP_MATERIAL_MAX;
    /* Match the compositor's resolved corner radius: normal CSD windows with
     * no explicit override (< 0) inherit HarmonyMetrics' rounded corners and
     * therefore use the cached rounded shadow path, not the content-alpha
     * shape path.  Treating them as alpha-shaped here damaged the full shadow
     * bounds on every content flush (#149). */
    float resolved_cr = 0.0f;
    if (!s->titled && s->backdrop_corner_radius < 0.0f && !s->menubar_extra && s->level < 20 &&
        s->w >= WM_MIN_WIN_W && s->h >= WM_MIN_WIN_H)
        resolved_cr = 1.0f;
    return sl_shadow_uses_alpha_shape(s->titled, s->opaque, has_backdrop, s->backdrop_corner_radius,
                                      resolved_cr);
}

/* Content changes on a content-alpha-shaped window also change its exterior
 * shadow/rim silhouette, so damage the full shadow support bounds. */
static void mark_win_content_or_shape_shadow_dirty_locked(const struct swin *s) {
    if (s == NULL)
        return;
    if (win_uses_content_alpha_shape_locked(s)) {
        mark_win_shadow_dirty_locked(s);
        return;
    }
    mark_win_content_dirty_locked(s);
}

static void mark_win_controls_dirty_locked(const struct swin *s, int tb_h, int smul) {
    if (s == NULL || !s->onscreen)
        return;
    if (s->titled) {
        ca_damage_mark_rect(s->x, s->y - tb_h, s->x + 76 * smul, s->y);
    } else {
        double sc = (double)smul;
        int32_t cw = hm_pt_to_px(HM_CSD_CONTROL_INSET_PT * 2.0 + 3.0 * HM_CSD_CONTROL_SIZE_PT +
                                     2.0 * HM_CSD_CONTROL_GAP_PT,
                                 sc);
        int32_t ch = hm_pt_to_px(HM_CSD_TITLEBAR_HEIGHT_PT, sc);
        ca_damage_mark_rect(s->x, s->y, s->x + cw, s->y + ch);
    }
}

static void mark_cursor_dirty(int32_t cx, int32_t cy) {
    int smul = (ca_render_server_get_titlebar_height() > CA_TITLEBAR_HEIGHT) ? 2 : 1;
    int w = g_cursor_bw > 0 ? g_cursor_bw : (32 * smul);
    int h = g_cursor_bh > 0 ? g_cursor_bh : (32 * smul);
    int pad = 16 * smul;
    ca_damage_mark_rect(cx - g_cursor_hx - pad, cy - g_cursor_hy - pad, cx - g_cursor_hx + w + pad,
                        cy - g_cursor_hy + h + pad);
}

void sls_on_display_modeset(uint32_t disp_w, uint32_t disp_h) {
    if (disp_w == 0 || disp_h == 0)
        return;
    int32_t cx = (int32_t)(disp_w / 2);
    int32_t cy = (int32_t)(disp_h / 2);
    int32_t hx = 0, hy = 0;
    int vis = 1;
    pthread_mutex_lock(&g_wlock);
    g_cursor_x = cx;
    g_cursor_y = cy;
    g_cursor_initialized = 1;
    g_pointer_delta_x = 0;
    g_pointer_delta_y = 0;
    g_abs_has_last = 0;
    sls_input_publish_locked();
    hx = g_cursor_hx;
    hy = g_cursor_hy;
    vis = g_cursor_visible;
    if (!ca_render_server_hw_cursor_available())
        mark_cursor_dirty(cx, cy);
    pthread_mutex_unlock(&g_wlock);
    if (ca_render_server_hw_cursor_available())
        ca_render_server_hw_cursor_update(cx, cy, hx, hy, vis);
    else
        ca_damage_mark_full();
    /* Raise the display-system-state seed and build the ordered change plan
     * (124, optional 112/113, 100, 114, 115). Delivery to client notifier
     * ports is pending the notifier transport. */
    sl_notify_event_t plan[6];
    pthread_mutex_lock(&g_wlock);
    g_display_seed = sl_notify_seed_next(g_display_seed);
    int plan_n = sl_notify_display_plan(g_display_seed, 0u, 0, plan, 6);
    pthread_mutex_unlock(&g_wlock);
    if (plan_n > 0)
        fprintf(stderr, "W6SKY display seed=%llu notifications=%d\n",
                (unsigned long long)g_display_seed, plan_n);
    sls_display_geometry_notify_publish();
}

static void mark_focus_transition_locked(uint32_t old_fwid, uint32_t new_fwid) {
    if (old_fwid == new_fwid)
        return;
    struct swin *ow = old_fwid ? swin_find(old_fwid) : NULL;
    struct swin *nw = new_fwid ? swin_find(new_fwid) : NULL;
    struct swin *windows[2] = {ow, nw};
    for (int i = 0; i < 2; i++) {
        struct swin *w = windows[i];
        if (w == NULL || !w->onscreen)
            continue;
        /* Focus changes style and bounds: damage the union of both states. */
        for (int focused = 0; focused <= 1; focused++) {
            sl_shadow_params_t sh;
            int has_shadow = resolve_win_shadow_locked(w, focused, &sh);
            mark_win_dirty_params_locked(w, has_shadow ? &sh : NULL);
        }
    }
    /* Damage only the left app-menu band of the top menu bar (clamped to display width) */
    uint32_t dw = 0, dh = 0;
    ca_render_server_get_display_size(&dw, &dh);
    int32_t mb_h = ca_render_server_get_menubar_height();
    int32_t band_w = (mb_h > 32) ? 960 : 480;
    if (dw > 0 && (int32_t)dw < band_w)
        band_w = (int32_t)dw;
    ca_damage_mark_rect(0, 0, band_w, mb_h);
}

static struct swin *wm_active_shield_locked(void) {
    struct swin *best = NULL;
    for (int i = 0; i < MAX_WIN; i++) {
        if (!g_wins[i].used || !g_wins[i].onscreen || g_wins[i].surface == NULL)
            continue;
        if (g_wins[i].level < CA_SHIELDING_WINDOW_LEVEL)
            continue;
        if (best == NULL || g_wins[i].level > best->level ||
            (g_wins[i].level == best->level && g_wins[i].z_order > best->z_order)) {
            best = &g_wins[i];
        }
    }
    return best;
}

static void wm_clear_grab_locked(void) {
    g_grab_wid = 0;
    g_grab_conn = NULL;
}

static void wm_clear_window_pointer_state_locked(uint32_t wid) {
    if (wid == 0)
        return;
    if (g_hover_traffic_wid == wid) {
        g_hover_traffic_wid = 0;
        g_hover_traffic_part = 0;
    }
    if (g_pressed_traffic_wid == wid) {
        g_pressed_traffic_wid = 0;
        g_pressed_traffic_part = 0;
    }
    if (g_drag_wid == wid)
        g_drag_wid = 0;
    if (g_ctl_wid == wid)
        g_ctl_wid = 0;
    if (g_resize_wid == wid)
        g_resize_wid = 0;
    if (g_grab_wid == wid)
        wm_clear_grab_locked();
    sls_ptr_queue_drop_wid(&g_ptr_transitions, wid);
}

#define WM_PRESS_LINGER_NS 300000000LL

/* Apps read raw clicks at their own pace. Until the slow ones have caught up, a window that
 * vanished because of a click still owns that click. */
static int wm_press_window_hidden_locked(void) {
    if (g_press_win.wid == 0 || sky_mono_ns() > g_press_until_ns)
        return 0;
    struct swin *s = swin_find(g_press_win.wid);
    return s == NULL || !s->onscreen || s->minimized || s->closed_by_wm;
}

static int wm_modal_grab_point_in_owner_locked(int32_t x, int32_t y, const struct sconn *owner,
                                               uint32_t grab_wid, uint32_t flags,
                                               uint32_t *out_hit_wid) {
    if (out_hit_wid != NULL)
        *out_hit_wid = 0u;
    if (owner == NULL || owner->dead)
        return 0;
    int tb_h = ca_render_server_get_titlebar_height();
    struct swin *best = NULL;
    for (int i = 0; i < MAX_WIN; i++) {
        struct swin *w = &g_wins[i];
        if (!w->used || !w->onscreen || w->minimized || w->closed_by_wm)
            continue;
        if (w->ignores_mouse_events)
            continue;
        if (w->conn != owner)
            continue;
        if ((flags & CA_INPUT_GRAB_WINDOW_ONLY) != 0u && w->wid != grab_wid)
            continue;
        if (w->surface == NULL && w->wid != grab_wid)
            continue;
        int top = w->titled ? (w->y - tb_h) : w->y;
        if (x >= w->x && x < w->x + w->w && y >= top && y < w->y + w->h &&
            sls_window_input_rect_contains(x, y, w->x, w->y, w->has_input_rect, w->input_x,
                                           w->input_y, w->input_w, w->input_h)) {
            if (best == NULL || w->level > best->level ||
                (w->level == best->level && w->z_order > best->z_order)) {
                best = w;
            }
        }
    }
    if (best != NULL) {
        if (out_hit_wid != NULL)
            *out_hit_wid = best->wid;
        return 1;
    }
    return 0;
}

static void wm_on_shield_activated_locked(uint32_t *out_dismissed_grab_wid) {
    if (out_dismissed_grab_wid != NULL)
        *out_dismissed_grab_wid = 0u;
    if (wm_active_shield_locked() == NULL)
        return;
    if (g_switcher.active) {
        g_switcher.active = 0;
        wm_mark_switcher_dirty_locked();
    }
    g_switcher.suppress_tab_up = 0;
    g_switcher.suppress_esc_up = 0;
    g_drag_wid = 0;
    g_resize_wid = 0;
    g_hover_traffic_wid = 0;
    g_hover_traffic_part = 0;
    g_pressed_traffic_wid = 0;
    g_pressed_traffic_part = 0;
    wm_clear_grab_locked();
    if (sls_modal_grab_force_clear(&g_modal_grab, out_dismissed_grab_wid))
        g_modal_grab_conn = NULL;
    memset(&g_ptr_transitions, 0, sizeof(g_ptr_transitions));
    if (sls_pointer_reassociate_locked())
        sls_input_publish_locked();
}

static void wm_recompute_focus_locked(void) {
    struct swin *shield = wm_active_shield_locked();
    if (shield != NULL) {
        g_focused_wid = shield->wid;
        sls_pointer_note_focus_locked();
        return;
    }
    sl_focus_rank_t ranks[MAX_WIN];
    int32_t mb_h = ca_render_server_get_menubar_height();
    for (int i = 0; i < MAX_WIN; i++) {
        struct swin *w = &g_wins[i];
        int eligible =
            sl_focus_win_recompute_ok(w->used, w->onscreen, w->surface != NULL, w->menubar_extra,
                                      w->level, w->titled, w->y, w->h, mb_h);
        ranks[i].wid = w->wid;
        ranks[i].level = w->level;
        ranks[i].z_order = w->z_order;
        ranks[i].eligible = (unsigned char)(eligible ? 1 : 0);
    }
    g_focused_wid = sl_focus_pick_normal(ranks, MAX_WIN);
    sls_pointer_note_focus_locked();
}

static void wm_apply_order_focus_locked(struct swin *s, uint32_t old_fwid) {
    struct swin *shield = wm_active_shield_locked();
    struct swin *kw = g_key_wid ? swin_find(g_key_wid) : NULL;
    int key_usable =
        kw != NULL &&
        sl_focus_win_key_usable(kw->used, kw->onscreen, kw->surface != NULL, kw->menubar_extra,
                                kw->level, kw->closed_by_wm, kw->minimized);
    int helper_order = sl_focus_order_is_helper(s->wid, g_key_wid, s->titled, s->level);
    sl_focus_plan_t plan = sl_focus_plan_order(old_fwid, shield != NULL ? shield->wid : 0u,
                                               helper_order, g_key_wid, key_usable);
    if (plan.action == SL_FOCUS_SET)
        g_focused_wid = plan.focus_wid;
    else if (plan.action == SL_FOCUS_RECOMPUTE)
        wm_recompute_focus_locked();
    sls_pointer_note_focus_locked();
}

/* System UI owns the lock shield, menu bar and Dock; no client may hide it. */
static int wm_pid_is_system_ui(pid_t pid) {
    static const char *const protected_names[] = {"loginwindow", "SkyLightServer", "WindowServer",
                                                  "Dock", "SystemUIServer"};
    char name[CA_TITLE_MAX];
    memset(name, 0, sizeof(name));
    if (pid <= 0 || proc_name(pid, name, (uint32_t)sizeof(name)) <= 0 || name[0] == '\0')
        return 0;
    for (size_t i = 0; i < sizeof(protected_names) / sizeof(protected_names[0]); i++) {
        if (strcmp(name, protected_names[i]) == 0)
            return 1;
    }
    return 0;
}

/* Process-wide hide/show.  Hiding clears onscreen for every currently ordered
 * front window of the target process and records that it should be restored;
 * showing puts exactly those windows back.  The same server state backs the
 * client-side ShowHideProcess/IsProcessVisible Process Manager entry points.
 * System UI cannot be hidden, and windows at or above the shielding level are
 * never hidden; a hidden app may still show a shield window. */
static int wm_set_app_hidden_locked(pid_t pid, int hidden, int *out_dirty,
                                    uint32_t *out_dismissed_wid, uint32_t *out_dismissed_reason) {
    if (out_dismissed_wid != NULL)
        *out_dismissed_wid = 0u;
    if (out_dismissed_reason != NULL)
        *out_dismissed_reason = CA_GRAB_DISMISS_NONE;
    if (hidden && wm_pid_is_system_ui(pid)) {
        if (out_dirty != NULL)
            *out_dirty = 0;
        return 0;
    }
    int found = 0;
    int dirty = 0;
    uint32_t old_fwid = g_focused_wid;
    uint32_t restore_focus = 0;
    uint32_t restore_key = 0;
    for (struct sconn *c = g_conns; c != NULL; c = c->next) {
        if (c->dead || c->pid != pid)
            continue;
        found = 1;
        if (c->app_hidden == (hidden ? 1 : 0))
            continue;
        c->app_hidden = hidden ? 1 : 0;
        if (hidden) {
            struct swin *fw = g_focused_wid ? swin_find(g_focused_wid) : NULL;
            struct swin *kw = g_key_wid ? swin_find(g_key_wid) : NULL;
            c->hidden_focus_wid = (fw != NULL && fw->conn == c) ? g_focused_wid : 0u;
            c->hidden_key_wid = (kw != NULL && kw->conn == c) ? g_key_wid : 0u;
            for (int i = 0; i < MAX_WIN; i++) {
                struct swin *w = &g_wins[i];
                if (!w->used || w->conn != c)
                    continue;
                if (w->level >= CA_SHIELDING_WINDOW_LEVEL) {
                    /* Shield and higher windows are never hidden. */
                    w->hidden_by_app = 0;
                    continue;
                }
                w->hidden_by_app = 0;
                if (!w->onscreen)
                    continue;
                if (w->surface != NULL) {
                    mark_win_dirty_locked(w);
                    dirty = 1;
                }
                w->hidden_by_app = 1;
                w->onscreen = 0;
                if (g_resize_wid == w->wid) {
                    w->live_resizing = 0;
                    w->resize_blit_latched = 0;
                }
                wm_clear_window_pointer_state_locked(w->wid);
                if (sls_modal_grab_on_window_hidden(&g_modal_grab, w->wid, out_dismissed_wid)) {
                    g_modal_grab_conn = NULL;
                    if (out_dismissed_reason != NULL)
                        *out_dismissed_reason = CA_GRAB_DISMISS_WINDOW_CLOSED;
                }
            }
        } else {
            uint32_t focus = c->hidden_focus_wid;
            uint32_t key = c->hidden_key_wid;
            c->hidden_focus_wid = 0u;
            c->hidden_key_wid = 0u;
            for (int i = 0; i < MAX_WIN; i++) {
                struct swin *w = &g_wins[i];
                if (!w->used || w->conn != c || !w->hidden_by_app)
                    continue;
                w->hidden_by_app = 0;
                if (w->minimized || w->closed_by_wm)
                    continue;
                w->onscreen = 1;
                if (w->surface != NULL) {
                    mark_win_dirty_locked(w);
                    dirty = 1;
                }
            }
            struct swin *rf = focus ? swin_find(focus) : NULL;
            if (rf != NULL && rf->conn == c && rf->onscreen) {
                restore_focus = focus;
                struct swin *rk = key ? swin_find(key) : NULL;
                restore_key = (rk != NULL && rk->conn == c && rk->onscreen) ? key : focus;
            }
        }
    }
    if (!found) {
        if (out_dirty != NULL)
            *out_dirty = 0;
        return 0;
    }
    if (hidden) {
        struct swin *fw = g_focused_wid ? swin_find(g_focused_wid) : NULL;
        if (fw != NULL && fw->conn != NULL && fw->conn->app_hidden) {
            wm_recompute_focus_locked();
            struct swin *kw = g_key_wid ? swin_find(g_key_wid) : NULL;
            if (kw == NULL || !kw->onscreen || kw->conn == NULL || kw->conn->app_hidden)
                g_key_wid = g_focused_wid;
        }
    } else {
        if (restore_focus != 0)
            g_focused_wid = restore_focus;
        if (restore_key != 0)
            g_key_wid = restore_key;
        struct swin *fw = g_focused_wid ? swin_find(g_focused_wid) : NULL;
        if (fw == NULL || !fw->onscreen)
            wm_recompute_focus_locked();
        else
            sls_pointer_note_focus_locked();
        struct swin *kw = g_key_wid ? swin_find(g_key_wid) : NULL;
        if (kw == NULL || !kw->onscreen)
            g_key_wid = g_focused_wid;
    }
    if (old_fwid != g_focused_wid) {
        mark_focus_transition_locked(old_fwid, g_focused_wid);
        dirty = 1;
    }
    if (out_dirty != NULL)
        *out_dirty = dirty;
    return 1;
}

static void handle_app_hidden(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    (void)conn;
    ca_msg_app_hidden_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
    rep.header.msgh_size = sizeof(rep);
    rep.header.msgh_remote_port = reply_port;
    rep.header.msgh_id = CA_MSG_APP_HIDDEN + 100;
    if (reply_port == MACH_PORT_NULL)
        return;
    if (h->msgh_size < sizeof(ca_msg_app_hidden_req_t)) {
        rep.status = 1000;
        (void)ca_send_mach_reply(&rep.header, sizeof(rep), "BEHI");
        return;
    }
    const ca_msg_app_hidden_req_t *req = (const ca_msg_app_hidden_req_t *)h;
    if (req->pid <= 0 ||
        (req->action != CA_APP_HIDDEN_ACT_SET && req->action != CA_APP_HIDDEN_ACT_GET)) {
        rep.status = 1000;
        (void)ca_send_mach_reply(&rep.header, sizeof(rep), "BEHI");
        return;
    }
    int dirty = 0;
    uint32_t dismissed_grab_wid = 0u;
    uint32_t dismissed_grab_reason = CA_GRAB_DISMISS_NONE;
    int pub_focus = 0, pub_shield = 0, pub_winlist = 0;
    int found = 0;
    uint32_t hidden = 0;
    pthread_mutex_lock(&g_wlock);
    sls_winlist_snapshot_t wl_before, wl_after;
    wm_winlist_snapshot_locked(&wl_before);
    if (req->action == CA_APP_HIDDEN_ACT_SET) {
        found = wm_set_app_hidden_locked((pid_t)req->pid, req->hidden ? 1 : 0, &dirty,
                                         &dismissed_grab_wid, &dismissed_grab_reason);
    }
    for (struct sconn *c = g_conns; c != NULL; c = c->next) {
        if (!c->dead && c->pid == (pid_t)req->pid &&
            (req->action == CA_APP_HIDDEN_ACT_GET || found)) {
            if (req->action == CA_APP_HIDDEN_ACT_GET) {
                found = 1;
                hidden = c->app_hidden ? 1u : 0u;
                break;
            }
        }
    }
    if (req->action == CA_APP_HIDDEN_ACT_SET && found) {
        /* Report the resulting process state (all connections of the pid
         * share the same hide flag). */
        for (struct sconn *c = g_conns; c != NULL; c = c->next) {
            if (!c->dead && c->pid == (pid_t)req->pid) {
                hidden = c->app_hidden ? 1u : 0u;
                break;
            }
        }
    }
    wm_winlist_snapshot_locked(&wl_after);
    pub_focus = sls_focus_notify_needed_locked();
    pub_shield = sls_shield_notify_needed_locked();
    pub_winlist = sls_winlist_snapshot_changed(&wl_before, &wl_after);
    pthread_mutex_unlock(&g_wlock);
    if (pub_focus)
        sls_focus_notify_publish();
    if (pub_shield)
        sls_shield_notify_publish();
    if (pub_winlist)
        sls_window_list_notify_publish();
    if (dismissed_grab_wid != 0u)
        sls_modal_grab_notify_dismissed(dismissed_grab_wid, dismissed_grab_reason);
    if (dirty)
        ca_damage_notify();
    rep.found = found ? 1u : 0u;
    rep.hidden = hidden;
    rep.status = found ? 0 : 1000;
    (void)ca_send_mach_reply(&rep.header, sizeof(rep), "BEHI");
}

static uint32_t rand32(void) {
    uint32_t v = 0;
    arc4random_buf(&v, sizeof(v));
    return v;
}

static void make_uuid(void) {
    static const char hexd[] = "0123456789ABCDEF";
    unsigned char b[16];
    int o = 0;
    arc4random_buf(b, sizeof(b));
    for (int i = 0; i < 16; i++) {
        if (i == 4 || i == 6 || i == 8 || i == 10)
            g_uuid[o++] = '-';
        g_uuid[o++] = hexd[b[i] >> 4];
        g_uuid[o++] = hexd[b[i] & 0xf];
    }
    g_uuid[o] = '\0';
}

static mach_port_t new_conn_port(void) {
    mach_port_t p = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p) != KERN_SUCCESS)
        return MACH_PORT_NULL;
    if (mach_port_insert_right(mach_task_self(), p, p, MACH_MSG_TYPE_MAKE_SEND) != KERN_SUCCESS) {
        mach_port_destruct(mach_task_self(), p, 0, 0);
        return MACH_PORT_NULL;
    }
    return p;
}

typedef struct {
    mach_port_t port;
    struct sconn *conn;
} serve_arg_t;
static void *serve_thread(void *arg);

static int spawn_serve(mach_port_t port, struct sconn *conn) {
    serve_arg_t *a = malloc(sizeof(*a));
    pthread_t th;
    if (a == NULL)
        return -1;
    sconn_retain(conn);
    a->port = port;
    a->conn = conn;
    if (pthread_create(&th, NULL, serve_thread, a) != 0) {
        sconn_release(conn);
        free(a);
        return -1;
    }
    pthread_detach(th);
    return 0;
}

static void cleanup_descriptors(mach_msg_header_t *h) {
    if (!(h->msgh_bits & MACH_MSGH_BITS_COMPLEX))
        return;
    mach_msg_body_t *body = (mach_msg_body_t *)((char *)h + sizeof(*h));
    uint32_t *up = (uint32_t *)((char *)body + sizeof(*body));
    int count;
    memcpy(&count, &body->msgh_descriptor_count, sizeof(count));
    /* smallest descriptor is 12 bytes: never walk past the message */
    int maxcount = (int)((h->msgh_size - sizeof(*h) - sizeof(*body)) / 12);
    if (count > maxcount) {
        fprintf(stderr, "W4SKY descriptor count=%d exceeds message id=%d\n", count, h->msgh_id);
        count = maxcount;
    }
    for (int i = 0; i < count; i++) {
        mach_msg_type_descriptor_t *td = (mach_msg_type_descriptor_t *)up;
        unsigned int type = td->type;
        if (type == MACH_MSG_PORT_DESCRIPTOR) {
            mach_msg_port_descriptor_t *pd = (mach_msg_port_descriptor_t *)up;
            if (pd->name != MACH_PORT_NULL)
                mach_port_deallocate(mach_task_self(), pd->name);
            up += 3;
        } else if (type == MACH_MSG_OOL_DESCRIPTOR) {
            mach_msg_ool_descriptor_t *od = (mach_msg_ool_descriptor_t *)up;
            if (od->size > 0 && od->address != NULL)
                vm_deallocate(mach_task_self(), (vm_address_t)od->address, (vm_size_t)od->size);
            up += 4;
        } else if (type == MACH_MSG_OOL_PORTS_DESCRIPTOR) {
            mach_msg_ool_ports_descriptor_t *op = (mach_msg_ool_ports_descriptor_t *)up;
            mach_port_t *ports = (mach_port_t *)op->address;
            for (unsigned int j = 0; j < op->count; j++)
                if (ports[j] != MACH_PORT_NULL)
                    mach_port_deallocate(mach_task_self(), ports[j]);
            if (op->count > 0 && op->address != NULL)
                vm_deallocate(mach_task_self(), (vm_address_t)op->address,
                              (vm_size_t)round_page(op->count * sizeof(mach_port_t)));
            up += 4;
        } else {
            fprintf(stderr, "W4SKY descriptor type=%u id=%d (not cleaned)\n", type, h->msgh_id);
            break;
        }
    }
}

static void send_simple(mach_port_t reply_port, unsigned int req_bits, int req_id, int complex,
                        uint32_t *words, int nwords, uint32_t size) {
    unsigned char buf[256];
    mach_msg_header_t *h = (mach_msg_header_t *)buf;
    memset(buf, 0, sizeof(buf));
    size_t total = sizeof(mach_msg_header_t) + (size_t)nwords * 4;
    if (size != 0)
        total = size;
    h->msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0, 0,
                                      complex ? MACH_MSGH_BITS_COMPLEX : 0);
    (void)req_bits;
    h->msgh_size = (mach_msg_size_t)total;
    h->msgh_remote_port = reply_port;
    h->msgh_local_port = MACH_PORT_NULL;
    h->msgh_reserved = 0;
    h->msgh_id = req_id + 100;
    if (nwords > 0)
        memcpy(buf + sizeof(*h), words, (size_t)nwords * 4);
    (void)ca_send_mach_reply(h, (mach_msg_size_t)total, "W4SKY");
}

static void reply_error(mach_port_t reply_port, unsigned int req_bits, int req_id) {
    if (reply_port == MACH_PORT_NULL)
        return;
    uint32_t w[2];
    w[0] = 0x01000000u; /* NDR_record, MIG standard */
    w[1] = (uint32_t)MIG_BAD_ID;
    send_simple(reply_port, req_bits, req_id, 0, w, 2, 32);
}

static void handle_40202(mach_port_t reply_port, unsigned int req_bits, struct sconn *conn,
                         mach_msg_header_t *req) {
    if (conn == NULL) {
        conn = calloc(1, sizeof(*conn));
        if (conn != NULL) {
            conn->refcnt = 1; /* owned by handle_40202 until handed off */
            conn->activation_policy = -1;
            pthread_mutex_lock(&g_wlock);
            conn->owner_id = g_next_owner_id++;
            pthread_mutex_unlock(&g_wlock);
        }
    } else {
        sconn_retain(conn);
    }
    /* The request carries the client's two receive ports (W5/W6: the first is
     * the port SLSGetEventPort returns).  Keep a send right past the
     * post-dispatch descriptor cleanup so input events can be delivered. */
    pid_t sender_pid = extract_sender_pid(req);
    uint32_t sender_ver = extract_sender_pidversion(req);
    uint32_t *mw = (uint32_t *)req;
    if (conn != NULL && (req->msgh_bits & MACH_MSGH_BITS_COMPLEX) && mw[6] >= 2) {
        mach_port_t c0 = mw[7], c1 = mw[10];
        pthread_mutex_lock(&g_wlock);
        resolve_conn_identity_locked(conn, sender_pid, sender_ver);
        if (c0 != MACH_PORT_NULL &&
            mach_port_mod_refs(mach_task_self(), c0, MACH_PORT_RIGHT_SEND, 1) == KERN_SUCCESS)
            conn->client[0] = c0;
        if (c1 != MACH_PORT_NULL &&
            mach_port_mod_refs(mach_task_self(), c1, MACH_PORT_RIGHT_SEND, 1) == KERN_SUCCESS)
            conn->client[1] = c1;
        conn->next = g_conns;
        g_conns = conn;
        pthread_mutex_unlock(&g_wlock);
    }
    mach_port_t p0 = new_conn_port();
    mach_port_t p1 = new_conn_port();
    uint32_t ticket = rand32();
    if (ticket == 0)
        ticket = 1;
    if (conn != NULL) {
        conn->port[0] = p0;
        conn->port[1] = p1;
    }

    /* Arm MACH_NOTIFY_NO_SENDERS on p0 BEFORE moving the send right to the
     * client in 40302 so even an immediate SIGKILL cannot race past cleanup. */
    mach_port_t notify = MACH_PORT_NULL;
    int cleanup_armed = 0;
    if (conn != NULL && p0 != MACH_PORT_NULL) {
        mach_port_t prev = MACH_PORT_NULL;
        if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &notify) ==
                KERN_SUCCESS &&
            mach_port_insert_right(mach_task_self(), notify, notify, MACH_MSG_TYPE_MAKE_SEND) ==
                KERN_SUCCESS &&
            mach_port_request_notification(mach_task_self(), p0, MACH_NOTIFY_NO_SENDERS, 1, notify,
                                           MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev) == KERN_SUCCESS) {
            if (conn->client[0] != MACH_PORT_NULL) {
                mach_port_t prev_dn = MACH_PORT_NULL;
                (void)mach_port_request_notification(mach_task_self(), conn->client[0],
                                                     MACH_NOTIFY_DEAD_NAME, 0, notify,
                                                     MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev_dn);
                if (prev_dn != MACH_PORT_NULL)
                    mach_port_deallocate(mach_task_self(), prev_dn);
            }
            pthread_t th;
            struct cleanup_arg *ca = malloc(sizeof(*ca));
            if (ca != NULL) {
                sconn_retain(conn);
                ca->conn = conn;
                ca->notify = notify;
                if (pthread_create(&th, NULL, cleanup_thread_main, ca) == 0) {
                    pthread_detach(th);
                    cleanup_armed = 1;
                } else {
                    sconn_release(conn);
                    free(ca);
                }
            }
        }
        if (!cleanup_armed && notify != MACH_PORT_NULL) {
            mach_port_mod_refs(mach_task_self(), notify, MACH_PORT_RIGHT_SEND, -1);
            mach_port_mod_refs(mach_task_self(), notify, MACH_PORT_RIGHT_RECEIVE, -1);
        }
    }

    unsigned char buf[120];
    mach_msg_header_t *h = (mach_msg_header_t *)buf;
    uint32_t *w = (uint32_t *)buf;
    memset(buf, 0, sizeof(buf));
    h->msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0, 0, MACH_MSGH_BITS_COMPLEX);
    (void)req_bits;
    h->msgh_size = 120;
    h->msgh_remote_port = reply_port;
    h->msgh_local_port = MACH_PORT_NULL;
    h->msgh_reserved = 0;
    h->msgh_id = 40302;
    w[6] = 2;
    mach_msg_port_descriptor_t *d0 = (mach_msg_port_descriptor_t *)(buf + 28);
    mach_msg_port_descriptor_t *d1 = (mach_msg_port_descriptor_t *)(buf + 40);
    d0->name = p0;
    d0->disposition = MACH_MSG_TYPE_MOVE_SEND;
    d0->type = MACH_MSG_PORT_DESCRIPTOR;
    d1->name = p1;
    d1->disposition = MACH_MSG_TYPE_MOVE_SEND;
    d1->type = MACH_MSG_PORT_DESCRIPTOR;
    uint32_t *inl = (uint32_t *)(buf + 52);
    inl[0] = 0;
    inl[1] = 1;
    inl[2] = ticket;
    inl[3] = 0xa9;
    inl[4] = 0;
    inl[5] = 0x25;
    memcpy(buf + 76, g_uuid, 36);
    buf[76 + 36] = 0;
    fprintf(stderr, "W4SKY 40202 connect ticket=%08x ports=%u,%u\n", ticket, p0, p1);
    fflush(stderr);
    SKY_LOG_INFO("client connect ticket=%08x ports=%u,%u", ticket, p0, p1);
    kern_return_t kr = ca_send_mach_reply(h, 120, "W4SKY");
    if (kr != KERN_SUCCESS && ca_classify_reply_kr((int)kr) == CA_REPLY_ERROR) {
        SKY_LOG_ERROR("40302 connect reply send failed kr=%d", (int)kr);
    }
    if (p0 != MACH_PORT_NULL)
        spawn_serve(p0, conn);
    if (p1 != MACH_PORT_NULL)
        spawn_serve(p1, conn);
    sconn_release(conn);
}

static void handle_40208(mach_port_t reply_port, unsigned int req_bits) {
    mach_port_t p = new_conn_port();
    uint32_t c;
    pthread_mutex_lock(&g_lock);
    c = ++g_counter;
    pthread_mutex_unlock(&g_lock);
    unsigned char buf[56];
    mach_msg_header_t *h = (mach_msg_header_t *)buf;
    uint32_t *w = (uint32_t *)buf;
    memset(buf, 0, sizeof(buf));
    h->msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0, 0, MACH_MSGH_BITS_COMPLEX);
    (void)req_bits;
    h->msgh_size = 56;
    h->msgh_remote_port = reply_port;
    h->msgh_local_port = MACH_PORT_NULL;
    h->msgh_reserved = 0;
    h->msgh_id = 40308;
    w[6] = 1;
    mach_msg_port_descriptor_t *d = (mach_msg_port_descriptor_t *)(buf + 28);
    d->name = p;
    d->disposition = MACH_MSG_TYPE_MOVE_SEND;
    d->type = MACH_MSG_PORT_DESCRIPTOR;
    uint32_t *inl = (uint32_t *)(buf + 40);
    inl[0] = 0;
    inl[1] = 1;
    inl[2] = c;
    inl[3] = 0xa9;
    fprintf(stderr, "W4SKY 40208 counter=%u port=%u\n", c, p);
    fflush(stderr);
    (void)ca_send_mach_reply(h, 56, "W4SKY");
    if (p != MACH_PORT_NULL)
        spawn_serve(p, NULL);
}

/* ---- W6 window lifecycle (ids/layouts: Docs/arm64/W6.md) ---- */

static uint8_t g_conn_shmem[4096] __attribute__((aligned(4096)));

static mach_port_t make_conn_shmem_port(void) {
    memory_object_size_t sz = 0x40;
    mach_port_t mp = MACH_PORT_NULL;
    if (mach_make_memory_entry_64(mach_task_self(), &sz,
                                  (memory_object_offset_t)(uintptr_t)g_conn_shmem, VM_PROT_READ,
                                  &mp, MACH_PORT_NULL) != KERN_SUCCESS)
        return MACH_PORT_NULL;
    return mp;
}

static struct swin *swin_find(uint32_t wid) {
    for (int i = 0; i < MAX_WIN; i++)
        if (g_wins[i].used && g_wins[i].wid == wid)
            return &g_wins[i];
    return NULL;
}

static struct ssurf *ssurf_find_locked(uint32_t wid, uint32_t sid) {
    for (int i = 0; i < MAX_SURF; i++)
        if (g_surfs[i].used && g_surfs[i].wid == wid && g_surfs[i].sid == sid)
            return &g_surfs[i];
    return NULL;
}

static struct ssurf *ssurf_alloc_locked(uint32_t wid) {
    for (int i = 0; i < MAX_SURF; i++) {
        if (!g_surfs[i].used) {
            memset(&g_surfs[i], 0, sizeof(g_surfs[i]));
            g_surfs[i].used = 1;
            g_surfs[i].wid = wid;
            g_surfs[i].sid = g_next_surface_id++;
            if (g_next_surface_id == 0)
                g_next_surface_id = 1;
            return &g_surfs[i];
        }
    }
    return NULL;
}

static void ssurf_clear_window_locked(uint32_t wid) {
    for (int i = 0; i < MAX_SURF; i++)
        if (g_surfs[i].used && g_surfs[i].wid == wid)
            g_surfs[i].used = 0;
}

static struct sconn *msg_conn_locked(mach_msg_header_t *h, struct sconn *conn) {
    if (conn != NULL && !conn->dead)
        return conn;
    if (h != NULL) {
        mach_port_t lp = h->msgh_local_port;
        for (struct sconn *c = g_conns; c != NULL; c = c->next)
            if (!c->dead && (c->port[0] == lp || c->port[1] == lp))
                return c;
    }
    return NULL;
}

static void kf_free_node(kf_node_t *n) {
    if (n == NULL)
        return;
    kf_entry_t *e = n->entries;
    while (e != NULL) {
        kf_entry_t *nx = e->next;
        free(e);
        e = nx;
    }
    free(n);
}

static struct sconn *kf_node_conn_locked(const kf_node_t *n) {
    if (n == NULL)
        return NULL;
    for (struct sconn *c = g_conns; c != NULL; c = c->next) {
        if (!c->dead && c->owner_id == n->conn_id)
            return c;
    }
    if (n->pid > 0) {
        for (struct sconn *c = g_conns; c != NULL; c = c->next) {
            if (!c->dead && c->pid == n->pid)
                return c;
        }
    }
    return NULL;
}

static struct sconn *kf_frontmost_locked(void) {
    if (g_focused_wid != 0) {
        struct swin *w = swin_find(g_focused_wid);
        if (w != NULL && w->conn != NULL && !w->conn->dead)
            return w->conn;
    }
    if (g_key_wid != 0) {
        struct swin *w = swin_find(g_key_wid);
        if (w != NULL && w->conn != NULL && !w->conn->dead)
            return w->conn;
    }
    for (struct sconn *c = g_conns; c != NULL; c = c->next)
        if (!c->dead)
            return c;
    return NULL;
}

static int kf_same_process(const struct sconn *a, const struct sconn *b) {
    if (a == NULL || b == NULL)
        return 0;
    if (a == b)
        return 1;
    if (a->pid > 0 && a->pid == b->pid)
        return 1;
    return a->owner_id == b->owner_id;
}

static int kf_node_has_id(const kf_node_t *n, int32_t id) {
    for (const kf_entry_t *e = n != NULL ? n->entries : NULL; e != NULL; e = e->next)
        if (e->theft_id == id)
            return 1;
    return 0;
}

static int kf_node_remove_entry(kf_node_t *n, int32_t id) {
    kf_entry_t **pp = n != NULL ? &n->entries : NULL;
    while (pp != NULL && *pp != NULL) {
        if ((*pp)->theft_id == id) {
            kf_entry_t *drop = *pp;
            *pp = drop->next;
            free(drop);
            return 1;
        }
        pp = &(*pp)->next;
    }
    return 0;
}

static void kf_unlink_node_locked(kf_node_t *n) {
    kf_node_t **pp = &g_kf_head;
    while (*pp != NULL) {
        if (*pp == n) {
            *pp = n->next;
            n->next = NULL;
            return;
        }
        pp = &(*pp)->next;
    }
}

static void kf_remove_conn_locked(uint32_t owner_id, pid_t pid) {
    kf_node_t **pp = &g_kf_head;
    while (*pp != NULL) {
        kf_node_t *n = *pp;
        if (n->conn_id == owner_id || (pid > 0 && n->pid == pid)) {
            *pp = n->next;
            kf_free_node(n);
        } else {
            pp = &n->next;
        }
    }
}

static int32_t kf_next_theft_id_locked(void) {
    int32_t id = 0x65;
    if (g_kf_next_id != 0x7fffffff)
        id = g_kf_next_id + 1;
    g_kf_next_id = id;
    return id;
}

static int32_t kf_steal_locked(struct sconn *conn, uint32_t options, int *out_id) {
    if (conn == NULL || conn->dead)
        return -600;
    if (g_kf_head != NULL) {
        struct sconn *topc = kf_node_conn_locked(g_kf_head);
        if (out_id == NULL) {
            if (topc != NULL && kf_same_process(conn, topc))
                return ((options & 0x200u) != 0u) ? 1010 : 0;
        } else if (topc != NULL) {
            if (topc == conn || ((options & 0x200u) != 0u && kf_same_process(conn, topc)))
                return 1010;
        }
    }
    if (out_id == NULL && g_kf_head != NULL && g_kf_head->conn_id == conn->owner_id &&
        kf_node_has_id(g_kf_head, 0))
        return 0;
    kf_node_t *node = NULL;
    for (kf_node_t *n = g_kf_head; n != NULL; n = n->next) {
        if (n->conn_id == conn->owner_id) {
            node = n;
            break;
        }
    }
    if (node != NULL)
        kf_unlink_node_locked(node);
    else {
        node = (kf_node_t *)calloc(1, sizeof(*node));
        if (node == NULL)
            return 1000;
    }
    node->conn_id = conn->owner_id;
    node->pid = conn->pid;
    if (out_id == NULL) {
        if (!kf_node_has_id(node, 0)) {
            kf_entry_t *e = (kf_entry_t *)calloc(1, sizeof(*e));
            if (e == NULL) {
                kf_free_node(node);
                return 1000;
            }
            e->theft_id = 0;
            e->options = options;
            e->next = node->entries;
            node->entries = e;
        }
    } else {
        kf_entry_t *e = (kf_entry_t *)calloc(1, sizeof(*e));
        if (e == NULL) {
            kf_free_node(node);
            return 1000;
        }
        e->theft_id = kf_next_theft_id_locked();
        e->options = options;
        e->next = node->entries;
        node->entries = e;
        *out_id = e->theft_id;
    }
    node->next = g_kf_head;
    g_kf_head = node;
    return 0;
}

static int32_t kf_release_locked(struct sconn *conn, int32_t theft_id) {
    if (conn == NULL || conn->dead)
        return -600;
    if (kf_frontmost_locked() == NULL)
        return -600;
    if (theft_id == 0) {
        kf_node_t *node = NULL;
        for (kf_node_t *n = g_kf_head; n != NULL; n = n->next) {
            if (n->conn_id == conn->owner_id) {
                node = n;
                break;
            }
        }
        if (node == NULL && conn->pid > 0) {
            for (kf_node_t *n = g_kf_head; n != NULL; n = n->next) {
                if (n->pid == conn->pid) {
                    node = n;
                    break;
                }
            }
        }
        if (node == NULL || !kf_node_remove_entry(node, 0))
            return -50;
        if (node->entries == NULL) {
            kf_unlink_node_locked(node);
            kf_free_node(node);
        }
        return 0;
    }
    for (kf_node_t *n = g_kf_head; n != NULL; n = n->next) {
        if (kf_node_remove_entry(n, theft_id)) {
            if (n->entries == NULL) {
                kf_unlink_node_locked(n);
                kf_free_node(n);
            }
            return 0;
        }
    }
    return 1010;
}

static struct sconn *kf_typing_conn_locked(void) {
    for (kf_node_t *n = g_kf_head; n != NULL; n = n->next) {
        for (kf_entry_t *e = n->entries; e != NULL; e = e->next) {
            if ((e->options & 0x400u) == 0u) {
                struct sconn *c = kf_node_conn_locked(n);
                if (c != NULL)
                    return c;
            }
        }
    }
    return kf_frontmost_locked();
}

static int sl_post_event_record_valid(const uint8_t *p, uint32_t len) {
    if (len == 0)
        return 1001;
    if (len < 4)
        return 1000;
    uint32_t lead =
        ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
    if (lead < 1u || lead > 3u)
        return 1000;
    uint32_t pos = 4;
    while (pos < len) {
        if (len - pos < 4)
            return 1000;
        uint32_t tag = ((uint32_t)p[pos] << 24) | ((uint32_t)p[pos + 1] << 16) |
                       ((uint32_t)p[pos + 2] << 8) | (uint32_t)p[pos + 3];
        pos += 4;
        uint32_t type = tag >> 16;
        uint32_t cls = (tag >> 14) & 3u;
        if (type != 1u && type != 2u)
            return 1000;
        uint32_t width;
        if (cls == 0u)
            width = 8;
        else if (cls == 1u)
            width = 4;
        else if (cls == 3u)
            width = (type == 2u) ? 8u : 4u;
        else
            return 1000;
        if (len - pos < width)
            return 1000;
        pos += width;
    }
    return 0;
}

/* First OOL payload of a complex request is the serialized bounded region.
 * Validate the whole stream against the received OOL byte count and never
 * read past that size; derive the union bounds across all bands. */
static int region_from_msg(mach_msg_header_t *h, int *x, int *y, int *w, int *ht) {
    *x = *y = *w = *ht = 0;
    if (h == NULL || !(h->msgh_bits & MACH_MSGH_BITS_COMPLEX))
        return 0;
    if (h->msgh_size < 44u) /* header + descriptor count + one 4-word OOL descriptor */
        return 0;
    uint32_t *mw = (uint32_t *)h;
    if (mw[6] < 1u)
        return 0;
    uint64_t addr = (uint64_t)mw[7] | ((uint64_t)mw[8] << 32);
    if (addr == 0)
        return 0;
    size_t size = (size_t)mw[10];
    if (size < 12u)
        return 0;
    int32_t bounds[4];
    if (!sl_region_wire_parse((const void *)(uintptr_t)addr, size, NULL, NULL, bounds))
        return 0;
    *x = bounds[0];
    *y = bounds[1];
    *w = bounds[2] - bounds[0];
    *ht = bounds[3] - bounds[1];
    return 1;
}

static void reply_retcode(mach_port_t reply_port, int req_id, int ret) {
    uint32_t w[3] = {0, 1, (uint32_t)ret};
    send_simple(reply_port, 0, req_id, 0, w, 3, 36);
}

static void reply_shape_bounds(mach_port_t reply_port, int req_id, int ret, int32_t x, int32_t y,
                               int32_t w, int32_t h) {
    uint32_t words[10];
    words[0] = 0;
    words[1] = 1;
    words[2] = (uint32_t)ret;
    words[3] = (uint32_t)x;
    words[4] = (uint32_t)y;
    words[5] = (uint32_t)w;
    words[6] = (uint32_t)h;
    send_simple(reply_port, 0, req_id, 0, words, 7, 52);
}

static void reply_value_body(mach_port_t reply_port, int req_id, int ret, uint32_t bits) {
    uint8_t body[16];
    sl_wire_fill_value_body(body, ret, bits);
    send_simple(reply_port, 0, req_id, 0, (uint32_t *)body, 4, 40);
}

static void reply_frame_bounds_body(mach_port_t reply_port, int req_id, int ret, double x, double y,
                                    double w, double h) {
    uint8_t body[44];
    sl_wire_fill_frame_bounds_body(body, ret, x, y, w, h);
    send_simple(reply_port, 0, req_id, 0, (uint32_t *)body, 11, 68);
}

static int32_t sls_clamp_win_y(int32_t y, int32_t w, int32_t h, int titled, int menubar_extra,
                               int32_t level) {
    uint32_t dw = 0, dh = 0;
    float sc = 1.0f;
    ca_render_server_get_display_metrics(NULL, &dw, &dh, &sc);
    return sls_clamp_window_y_below_menubar(y, w, h, titled, menubar_extra, level, dw, dh, sc);
}

static void handle_30263(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    uint32_t *req = (uint32_t *)h;
    int32_t err = sl_wire_create_error(h->msgh_bits, h->msgh_size, req[6], req[9], req[10], req[14],
                                       (int32_t)req[13]);
    if (err != 0) {
        reply_retcode(reply_port, 30263, err);
        return;
    }
    int x, y, w, ht;
    if (!region_from_msg(h, &x, &y, &w, &ht)) {
        reply_retcode(reply_port, 30263, SL_WIRE_ERR_BAD_ARGS);
        return;
    }
    mach_port_t wp = MACH_PORT_NULL;
    uint32_t wid = 0;
    pthread_mutex_lock(&g_wlock);
    for (int i = 0; i < MAX_WIN; i++) {
        if (!g_wins[i].used) {
            wp = new_conn_port();
            wid = g_next_wid++;
            memset(&g_wins[i], 0, sizeof(g_wins[i]));
            g_wins[i].used = 1;
            g_wins[i].wid = wid;
            g_wins[i].port = wp;
            g_wins[i].conn = conn;
            g_wins[i].x = x;
            g_wins[i].y = y;
            g_wins[i].w = w;
            g_wins[i].h = ht;
            g_wins[i].window_type = (int32_t)req[13];
            g_wins[i].alpha = 1.0f;
            g_wins[i].opaque = 1;
            g_wins[i].backdrop_corner_radius = -1.0f;
            g_wins[i].backdrop_tint_opacity = -1.0f;
            /* P0-DESK-2: Ensure Alacritty standard app windows receive a crisp,
             * draggable Harmony titlebar even when winit/AppKit skips set_title. */
            if (conn != NULL && strcasestr(conn->app_name, "alacritty") != NULL && w >= 160 &&
                ht >= 100) {
                g_wins[i].titled = 1;
                snprintf(g_wins[i].title, CA_TITLE_MAX, "Alacritty");
            }
            g_wins[i].y = sls_clamp_win_y(g_wins[i].y, g_wins[i].w, g_wins[i].h, g_wins[i].titled,
                                          g_wins[i].menubar_extra, g_wins[i].level);
            y = g_wins[i].y;
            break;
        }
    }
    pthread_mutex_unlock(&g_wlock);
    fprintf(stderr, "W6SKY 30263 create wid=%u bounds=%d,%d,%d,%d port=%u\n", wid, x, y, w, ht, wp);
    fflush(stderr);
    unsigned char buf[68];
    mach_msg_header_t *rh = (mach_msg_header_t *)buf;
    uint32_t *rw = (uint32_t *)buf;
    memset(buf, 0, sizeof(buf));
    rh->msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0, 0, MACH_MSGH_BITS_COMPLEX);
    rh->msgh_size = 68;
    rh->msgh_remote_port = reply_port;
    rh->msgh_id = 30363;
    rw[6] = 1;
    mach_msg_port_descriptor_t *d = (mach_msg_port_descriptor_t *)(buf + 28);
    d->name = wp;
    d->disposition = (wp != MACH_PORT_NULL) ? MACH_MSG_TYPE_MOVE_SEND : 0;
    d->type = MACH_MSG_PORT_DESCRIPTOR;
    rw[10] = 0;
    rw[11] = 1;
    rw[12] = wid;
    rw[13] = 0x000d3457;
    rw[14] = 0x00030007;
    rw[15] = 1;
    rw[16] = 0xdf7d28d9;
    (void)ca_send_mach_reply(rh, 68, "W6SKY");
}

size_t sls_collect_visible_windows(ca_window_snapshot_t *out, size_t max_count) {
    size_t n = 0;
    pthread_mutex_lock(&g_wlock);
    for (int i = 0; i < MAX_WIN && n < max_count; i++) {
        if (g_wins[i].used && g_wins[i].onscreen && g_wins[i].surface != NULL) {
            out[n].wid = g_wins[i].wid;
            out[n].x = g_wins[i].x;
            out[n].y = g_wins[i].y;
            out[n].w = g_wins[i].w;
            out[n].h = g_wins[i].h;
            out[n].level = g_wins[i].level;
            out[n].z_order = g_wins[i].z_order;
            out[n].alpha = g_wins[i].alpha;
            out[n].opaque = g_wins[i].opaque;
            out[n].titled = g_wins[i].titled;
            out[n].focused = (g_wins[i].wid == g_focused_wid);
            out[n].zoomed = g_wins[i].zoomed;
            out[n].resizing = g_wins[i].live_resizing;
            out[n].resize_blit = g_wins[i].resize_blit_latched;
            out[n].resize_part = g_wins[i].resize_blit_latched
                                     ? g_wins[i].resize_blit_part
                                     : ((g_wins[i].wid == g_resize_wid) ? g_resize_part : 0);
            out[n].resize_scale_num_w = g_wins[i].resize_scale_num_w;
            out[n].resize_scale_den_w = g_wins[i].resize_scale_den_w;
            out[n].resize_scale_num_h = g_wins[i].resize_scale_num_h;
            out[n].resize_scale_den_h = g_wins[i].resize_scale_den_h;
            out[n].dragging = (g_wins[i].wid == g_drag_wid) ? 1 : 0;
            out[n].menubar_extra = g_wins[i].menubar_extra;
            out[n].traffic_hover = (g_wins[i].wid == g_hover_traffic_wid) ? 1 : 0;
            out[n].hover_button = (g_wins[i].wid == g_hover_traffic_wid) ? g_hover_traffic_part : 0;
            out[n].pressed_button =
                (g_wins[i].wid == g_pressed_traffic_wid) ? g_pressed_traffic_part : 0;
            out[n].backdrop_material = g_wins[i].backdrop_material;
            out[n].backdrop_appearance = g_wins[i].backdrop_appearance;
            out[n].backdrop_blur_radius = g_wins[i].backdrop_blur_radius;
            out[n].backdrop_corner_radius = g_wins[i].backdrop_corner_radius;
            out[n].backdrop_tint_opacity = g_wins[i].backdrop_tint_opacity;
            out[n].shadow_custom = g_wins[i].shadow_custom;
            out[n].shadow_std_dev = g_wins[i].shadow_std_dev;
            out[n].shadow_density = g_wins[i].shadow_density;
            out[n].shadow_offset_x = g_wins[i].shadow_offset_x;
            out[n].shadow_offset_y = g_wins[i].shadow_offset_y;
            out[n].shadow_flags = g_wins[i].shadow_flags;
            out[n].content_rev = g_wins[i].content_rev;
            memcpy(out[n].title, g_wins[i].title, CA_TITLE_MAX);
            out[n].title[CA_TITLE_MAX - 1] = '\0';
            out[n].surface = (IOSurfaceRef)CFRetain(g_wins[i].surface);
            IOSurfaceIncrementUseCount(out[n].surface);
            n++;
        }
    }
    pthread_mutex_unlock(&g_wlock);

    /* Stable insertion sort back-to-front by (level ASC, z_order ASC). */
    for (size_t i = 1; i < n; i++) {
        ca_window_snapshot_t key = out[i];
        size_t j = i;
        while (j > 0 && (out[j - 1].level > key.level ||
                         (out[j - 1].level == key.level && out[j - 1].z_order > key.z_order))) {
            out[j] = out[j - 1];
            j--;
        }
        out[j] = key;
    }
    return n;
}

void sls_release_visible_windows(ca_window_snapshot_t *wins, size_t nwins) {
    if (wins == NULL || nwins == 0)
        return;
    pthread_mutex_lock(&g_wlock);
    for (size_t i = 0; i < nwins; i++) {
        if (wins[i].surface != NULL)
            IOSurfaceDecrementUseCount(wins[i].surface);
    }
    pthread_mutex_unlock(&g_wlock);
    for (size_t i = 0; i < nwins; i++) {
        if (wins[i].surface != NULL) {
            CFRelease(wins[i].surface);
            wins[i].surface = NULL;
        }
    }
}

void sls_get_desktop_snapshot(ca_desktop_snapshot_t *out) {
    if (out == NULL)
        return;
    memset(out, 0, sizeof(*out));
    pthread_mutex_lock(&g_wlock);
    out->session_ready = g_session_ready;
    out->login_mode = g_login_mode;
    for (int i = 0; i < MAX_WIN; i++) {
        if (g_wins[i].used && g_wins[i].onscreen && g_wins[i].menubar_extra &&
            g_wins[i].surface != NULL) {
            out->has_status_bar = 1;
            break;
        }
    }
    out->dark_mode = g_dark_mode;
    out->cursor_visible = g_cursor_visible;
    out->cursor_x = g_cursor_x;
    out->cursor_y = g_cursor_y;
    out->cursor_w = g_cursor_bw;
    out->cursor_h = g_cursor_bh;
    out->cursor_hx = g_cursor_hx;
    out->cursor_hy = g_cursor_hy;
    out->cursor_shape = g_cursor_shape;
    memcpy(out->cursor_bitmap, g_cursor_bitmap, sizeof(out->cursor_bitmap));
    out->min_anim_active = g_min_anim_active;
    out->min_anim_reverse = g_min_anim_reverse;
    out->min_src_x = g_min_src_x;
    out->min_src_y = g_min_src_y;
    out->min_src_w = g_min_src_w;
    out->min_src_h = g_min_src_h;
    out->min_dst_x = g_min_dst_x;
    out->min_dst_y = g_min_dst_y;
    out->min_dst_w = g_min_dst_w;
    out->min_dst_h = g_min_dst_h;
    out->min_progress = g_min_progress;
    out->min_anim_surface = (g_min_anim_active && g_min_anim_surface != NULL)
                                ? (IOSurfaceRef)CFRetain(g_min_anim_surface)
                                : NULL;
    out->shield_active = (wm_active_shield_locked() != NULL) ? 1 : 0;
    out->theme_family = g_harmony_theme_family;
    out->accent_color = g_harmony_accent_color;
    out->reduce_motion = g_harmony_reduce_motion;
    out->increase_contrast = g_harmony_increase_contrast;
    out->drag_overlay_active = g_dnd.active;
    if (g_dnd.active) {
        out->drag_overlay_x = g_dnd.x - g_dnd.hot_x;
        out->drag_overlay_y = g_dnd.y - g_dnd.hot_y;
        out->drag_overlay_w = g_dnd.img_w > 0 ? g_dnd.img_w : 48;
        out->drag_overlay_h = g_dnd.img_h > 0 ? g_dnd.img_h : 48;
        out->drag_overlay_op = g_dnd.accepted_op;
        out->drag_overlay_surface =
            g_dnd.overlay_surface != NULL ? (IOSurfaceRef)CFRetain(g_dnd.overlay_surface) : NULL;
    }
    out->focused_wid = g_focused_wid;
    struct swin *fw = g_focused_wid ? swin_find(g_focused_wid) : NULL;
    if (fw != NULL && fw->onscreen) {
        if (fw->title[0] != '\0')
            strncpy(out->active_title, fw->title, CA_TITLE_MAX - 1);
        if (fw->conn != NULL && fw->conn->app_name[0] != '\0')
            strncpy(out->active_app, fw->conn->app_name, CA_TITLE_MAX - 1);
        else if (fw->title[0] != '\0')
            strncpy(out->active_app, fw->title, CA_TITLE_MAX - 1);
        if (fw->conn != NULL && fw->conn->menu_items[0] != '\0')
            strncpy(out->active_menu, fw->conn->menu_items, CA_MENU_ITEMS_MAX - 1);
    } else if (g_active_title_override[0] != '\0') {
        strncpy(out->active_title, g_active_title_override, CA_TITLE_MAX - 1);
        strncpy(out->active_app, g_active_title_override, CA_TITLE_MAX - 1);
    } else {
        strncpy(out->active_title, "Desktop", CA_TITLE_MAX - 1);
        strncpy(out->active_app, "EdenOS", CA_TITLE_MAX - 1);
    }
    out->active_title[CA_TITLE_MAX - 1] = '\0';
    out->active_app[CA_TITLE_MAX - 1] = '\0';
    out->active_menu[CA_MENU_ITEMS_MAX - 1] = '\0';
    out->switcher_active = g_switcher.active;
    out->switcher_count = g_switcher.count;
    out->switcher_selected = g_switcher.selected;
    for (int i = 0; i < g_switcher.count && i < CA_SWITCHER_MAX_APPS; i++) {
        strncpy(out->switcher_apps[i], g_switcher_apps[i], CA_TITLE_MAX - 1);
        out->switcher_apps[i][CA_TITLE_MAX - 1] = '\0';
    }
    pthread_mutex_unlock(&g_wlock);
}

void sls_get_choreography_stats(ca_choreography_stats_t *out) {
    if (out == NULL)
        return;
    memset(out, 0, sizeof(*out));
    pthread_mutex_lock(&g_wlock);
    out->anim_active = (uint32_t)(g_min_anim_active ? 1 : 0);
    out->shield_active = (uint32_t)(wm_active_shield_locked() != NULL ? 1 : 0);
    out->shield_blocked_events = g_shield_blocked_events;
    out->session_resets = g_session_resets;
    pthread_mutex_unlock(&g_wlock);
}

void sls_broadcast_scale_change(float scale, uint32_t scale_changes) {
    pthread_mutex_lock(&g_wlock);
    for (struct sconn *c = g_conns; c != NULL; c = c->next) {
        if (c->dead || c->client[0] == MACH_PORT_NULL)
            continue;
        ca_msg_scale_notify_t msg;
        memset(&msg, 0, sizeof(msg));
        msg.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
        msg.header.msgh_size = sizeof(msg);
        msg.header.msgh_remote_port = c->client[0];
        msg.header.msgh_id = CA_NOTIFY_SCALE_CHANGED;
        msg.backing_scale = scale;
        msg.scale_changes = scale_changes;
        kern_return_t kr = mach_msg(&msg.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(msg), 0,
                                    MACH_PORT_NULL, 0, MACH_PORT_NULL);
        if (kr == MACH_SEND_INVALID_DEST) {
            mach_port_mod_refs(mach_task_self(), c->client[0], MACH_PORT_RIGHT_SEND, -1);
            c->client[0] = MACH_PORT_NULL;
        }
    }
    pthread_mutex_unlock(&g_wlock);
    sls_display_geometry_notify_publish();
}

void sls_get_server_stats(ca_server_stats_t *out) {
    if (out == NULL)
        return;
    memset(out, 0, sizeof(*out));
    pthread_mutex_lock(&g_wlock);
    for (int i = 0; i < MAX_WIN; i++) {
        if (g_wins[i].used) {
            out->active_windows++;
            if (g_wins[i].surface != NULL)
                out->active_surfaces++;
        }
    }
    for (struct sconn *c = g_conns; c != NULL; c = c->next) {
        if (!c->dead)
            out->active_connections++;
    }
    pthread_mutex_unlock(&g_wlock);
}

static int swin_conn_has_rights(const struct swin *s, const struct sconn *conn) {
    return sl_wire_holds_rights(s != NULL, s != NULL && s->conn == conn, conn == NULL);
}

static void handle_30008(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    uint32_t *w = (uint32_t *)h;
    uint32_t n = h->msgh_size >= 0x2cu ? w[10] : 0u;
    int32_t err = sl_wire_move_list_error(h->msgh_bits, h->msgh_size, n);
    if (err != 0) {
        reply_retcode(reply_port, 30008, err);
        return;
    }
    int32_t dx = (int32_t)w[8];
    int32_t dy = (int32_t)w[9];
    int dirty = 0;
    pthread_mutex_lock(&g_wlock);
    for (uint32_t i = 0; i < n; i++) {
        struct swin *s = swin_find(w[11 + i]);
        if (!swin_conn_has_rights(s, conn))
            continue;
        int nx = s->x + dx;
        int ny = sls_clamp_win_y(s->y + dy, s->w, s->h, s->titled, s->menubar_extra, s->level);
        if (nx == s->x && ny == s->y)
            continue;
        if (s->onscreen && s->surface != NULL) {
            mark_win_dirty_locked(s);
            dirty = 1;
        }
        s->x = nx;
        s->y = ny;
        if (dirty)
            mark_win_dirty_locked(s);
    }
    pthread_mutex_unlock(&g_wlock);
    if (dirty)
        ca_damage_notify();
    reply_retcode(reply_port, 30008, 0);
}

static void handle_30124(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 44u);
    if (err != 0) {
        reply_retcode(reply_port, 30124, err);
        return;
    }
    uint32_t *w = (uint32_t *)h;
    int32_t nx = (int32_t)w[8];
    int32_t ny = (int32_t)w[9];
    float interval = 0.0f;
    memcpy(&interval, &w[10], sizeof(interval));
    int wrc = sls_pointer_warp_points((float)nx, (float)ny);
    if (wrc != 0) {
        reply_retcode(reply_port, 30124, wrc);
        return;
    }
    reply_retcode(reply_port, 30124, sl_wire_warp_interval_ok(interval) ? 0 : 1007);
}

static void handle_30134(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x24u);
    if (err != 0) {
        reply_retcode(reply_port, 30134, err);
        return;
    }
    float f = 0.0f;
    memcpy(&f, (const uint8_t *)h + 0x20, sizeof(f));
    pthread_mutex_lock(&g_wlock);
    if (isfinite(f) && f > 0.0f && f < 16.0f)
        g_cursor_scale = f;
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 30134, 0);
}

static void handle_30135(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 24u);
    if (err != 0) {
        reply_retcode(reply_port, 30135, err);
        return;
    }
    uint32_t bits = 0;
    pthread_mutex_lock(&g_wlock);
    memcpy(&bits, &g_cursor_scale, sizeof(bits));
    pthread_mutex_unlock(&g_wlock);
    reply_value_body(reply_port, 30135, 0, bits);
}

static void handle_30293(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    uint8_t *msg = (uint8_t *)h;
    uint64_t ool_addr = 0;
    uint32_t ool_size = 0;
    if (h->msgh_size >= 0x2cu) {
        memcpy(&ool_addr, msg + 0x1c, sizeof(ool_addr));
        memcpy(&ool_size, msg + 0x28, sizeof(ool_size));
    }
    const uint8_t *ool = ool_addr != 0 ? (const uint8_t *)(uintptr_t)ool_addr : NULL;
    uint32_t owner = conn != NULL ? conn->owner_id : 0u;
    uint32_t cursor_id = 0;
    pthread_mutex_lock(&g_wlock);
    int err = sl_cursor_register(&g_cursor_reg, owner, msg, h->msgh_size, h->msgh_bits, ool,
                                 ool_size, &cursor_id);
    pthread_mutex_unlock(&g_wlock);
    if (err != 0)
        reply_retcode(reply_port, 30293, err);
    else
        reply_value_body(reply_port, 30293, 0, cursor_id);
}

static void handle_30294(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    uint8_t *msgbuf = NULL;
    uint8_t *oolbuf = NULL;
    uint32_t msgsize = 0, oolsize = 0;
    uint32_t owner = conn != NULL ? conn->owner_id : 0u;
    pthread_mutex_lock(&g_wlock);
    int err = sl_cursor_get_reply(&g_cursor_reg, owner, (const uint8_t *)h, h->msgh_size,
                                  h->msgh_bits, &msgbuf, &msgsize, &oolbuf, &oolsize);
    pthread_mutex_unlock(&g_wlock);
    if (err != 0) {
        reply_retcode(reply_port, 30294, err);
        return;
    }
    vm_size_t alloc_size = oolsize != 0 ? (vm_size_t)round_page(oolsize) : 0;
    vm_address_t addr = 0;
    if (alloc_size != 0 &&
        vm_allocate(mach_task_self(), &addr, alloc_size, VM_FLAGS_ANYWHERE) != KERN_SUCCESS) {
        free(msgbuf);
        free(oolbuf);
        reply_retcode(reply_port, 30294, 1000);
        return;
    }
    if (oolsize != 0 && addr != 0)
        memcpy((void *)(uintptr_t)addr, oolbuf, oolsize);
    mach_msg_header_t *rh = (mach_msg_header_t *)msgbuf;
    rh->msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0, 0, MACH_MSGH_BITS_COMPLEX);
    rh->msgh_size = msgsize;
    rh->msgh_remote_port = reply_port;
    rh->msgh_local_port = MACH_PORT_NULL;
    rh->msgh_reserved = 0;
    rh->msgh_id = 30394;
    if (oolsize != 0 && addr != 0) {
        mach_msg_ool_descriptor_t *d = (mach_msg_ool_descriptor_t *)(msgbuf + 0x1c);
        d->address = (void *)(uintptr_t)addr;
        d->deallocate = 0;
        d->copy = MACH_MSG_VIRTUAL_COPY;
        d->pad1 = 0;
        d->type = MACH_MSG_OOL_DESCRIPTOR;
        d->size = oolsize;
    }
    (void)ca_send_mach_reply(rh, msgsize, "W6SKY");
    if (addr != 0)
        vm_deallocate(mach_task_self(), addr, alloc_size);
    free(msgbuf);
    free(oolbuf);
}

static void handle_30283(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    sl_app_registration_t reg;
    int err = sl_app_create_validate((const uint8_t *)h, h->msgh_size, h->msgh_bits, &reg);
    if (err == 0 && conn != NULL && conn->app_registered)
        err = -50;
    if (err != 0) {
        reply_retcode(reply_port, 30283, err);
        return;
    }
    if (conn != NULL) {
        conn->app_registered = 1;
        conn->app_reg = reg;
        snprintf(conn->app_name, sizeof(conn->app_name), "%s", reg.name);
    }
    reply_retcode(reply_port, 30283, 0);
}

static void handle_30181(mach_port_t reply_port, mach_msg_header_t *h) {
    const uint8_t *msg = (const uint8_t *)h;
    uint64_t ool_addr = 0;
    uint32_t ool_size = 0;
    if (h->msgh_size >= 0x2cu) {
        memcpy(&ool_addr, msg + 0x1c, sizeof(ool_addr));
        memcpy(&ool_size, msg + 0x28, sizeof(ool_size));
    }
    const uint8_t *ool =
        ool_size != 0 && ool_addr != 0 ? (const uint8_t *)(uintptr_t)ool_addr : NULL;
    pthread_mutex_lock(&g_wlock);
    int err = sl_conn_prop_set(&g_conn_props, msg, h->msgh_size, h->msgh_bits, ool, ool_size);
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 30181, err);
}

static void handle_30182(mach_port_t reply_port, mach_msg_header_t *h) {
    uint8_t hdr[0x38];
    const uint8_t *data = NULL;
    uint32_t data_len = 0;
    pthread_mutex_lock(&g_wlock);
    int err = sl_conn_prop_get(&g_conn_props, (const uint8_t *)h, h->msgh_size, h->msgh_bits, hdr,
                               &data, &data_len);
    if (err == 0 && data_len != 0 && data != NULL) {
        /* Copy while the store lock is held: a concurrent set may replace it. */
        vm_size_t alloc = (vm_size_t)round_page(data_len);
        vm_address_t addr = 0;
        if (vm_allocate(mach_task_self(), &addr, alloc, VM_FLAGS_ANYWHERE) != KERN_SUCCESS) {
            err = 1000;
        } else {
            memcpy((void *)(uintptr_t)addr, data, data_len);
            mach_msg_header_t *rh = (mach_msg_header_t *)hdr;
            rh->msgh_bits =
                MACH_MSGH_BITS_SET(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0, 0, MACH_MSGH_BITS_COMPLEX);
            rh->msgh_size = sizeof(hdr);
            rh->msgh_remote_port = reply_port;
            rh->msgh_local_port = MACH_PORT_NULL;
            rh->msgh_reserved = 0;
            rh->msgh_id = 30282;
            mach_msg_ool_descriptor_t *d = (mach_msg_ool_descriptor_t *)(hdr + 0x1c);
            d->address = (void *)(uintptr_t)addr;
            d->deallocate = 0;
            d->copy = MACH_MSG_VIRTUAL_COPY;
            d->pad1 = 0;
            d->type = MACH_MSG_OOL_DESCRIPTOR;
            d->size = data_len;
            pthread_mutex_unlock(&g_wlock);
            (void)ca_send_mach_reply(rh, sizeof(hdr), "W6SKY");
            vm_deallocate(mach_task_self(), addr, alloc);
            return;
        }
    }
    pthread_mutex_unlock(&g_wlock);
    if (err != 0) {
        reply_retcode(reply_port, 30182, err);
        return;
    }
    mach_msg_header_t *rh = (mach_msg_header_t *)hdr;
    rh->msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0, 0, MACH_MSGH_BITS_COMPLEX);
    rh->msgh_size = sizeof(hdr);
    rh->msgh_remote_port = reply_port;
    rh->msgh_local_port = MACH_PORT_NULL;
    rh->msgh_reserved = 0;
    rh->msgh_id = 30282;
    (void)ca_send_mach_reply(rh, sizeof(hdr), "W6SKY");
}

static struct sconn *sconn_find_owner_locked(uint32_t owner) {
    for (struct sconn *c = g_conns; c != NULL; c = c->next)
        if (c->owner_id == owner && !c->dead)
            return c;
    return NULL;
}

static void reply_pair(mach_port_t reply_port, int req_id, uint32_t a, uint32_t b) {
    uint8_t body[20];
    sl_wire_fill_value_body(body, 0, a);
    memcpy(body + 16, &b, sizeof(b));
    send_simple(reply_port, 0, req_id, 0, (uint32_t *)body, 5, 44);
}

static void handle_tap_place(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn,
                             int on_connection) {
    const uint8_t *msg = (const uint8_t *)h;
    int err = sl_tap_place_validate(msg, h->msgh_size, h->msgh_bits);
    if (err != 0) {
        reply_retcode(reply_port, on_connection ? 32029 : 32028, err);
        return;
    }
    uint32_t owner = conn != NULL ? conn->owner_id : 0u;
    int pid = conn != NULL ? conn->pid : 0;
    pthread_mutex_lock(&g_wlock);
    if (on_connection) {
        uint32_t target = sl_tap_rd32(msg + 0x1c);
        struct sconn *o = sconn_find_owner_locked(target);
        if (o == NULL) {
            pthread_mutex_unlock(&g_wlock);
            reply_retcode(reply_port, 32029, SL_TAP_ERR_NOT_FOUND);
            return;
        }
        owner = o->owner_id;
        pid = o->pid;
    }
    uint32_t id = 0, mask = 0;
    err = sl_tap_place(&g_taps, msg, owner, pid, &id, &mask);
    pthread_mutex_unlock(&g_wlock);
    if (err != 0)
        reply_retcode(reply_port, on_connection ? 32029 : 32028, err);
    else
        reply_pair(reply_port, on_connection ? 32029 : 32028, id, mask);
}

static void handle_32030(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x24u);
    if (err != 0) {
        reply_retcode(reply_port, 32030, err);
        return;
    }
    uint32_t id = sl_tap_rd32((const uint8_t *)h + 0x20);
    pthread_mutex_lock(&g_wlock);
    int ret = sl_tap_release(&g_taps, id);
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 32030, ret);
}

static void handle_32031(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 32031, err);
        return;
    }
    const uint8_t *msg = (const uint8_t *)h;
    pthread_mutex_lock(&g_wlock);
    int ret = sl_tap_enable(&g_taps, sl_tap_rd32(msg + 0x20), sl_tap_rd32(msg + 0x24) != 0);
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 32031, ret);
}

static void handle_32032(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x24u);
    if (err != 0) {
        reply_retcode(reply_port, 32032, err);
        return;
    }
    uint32_t enabled = 0;
    pthread_mutex_lock(&g_wlock);
    int ret = sl_tap_is_enabled(&g_taps, sl_tap_rd32((const uint8_t *)h + 0x20), &enabled);
    pthread_mutex_unlock(&g_wlock);
    if (ret != 0)
        reply_retcode(reply_port, 32032, ret);
    else
        reply_value_body(reply_port, 32032, 0, enabled);
}

static void handle_32033(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x2cu);
    if (err != 0) {
        reply_retcode(reply_port, 32033, err);
        return;
    }
    const uint8_t *msg = (const uint8_t *)h;
    uint32_t seq = sl_tap_rd32(msg + 0x24);
    uint32_t id = sl_tap_rd32(msg + 0x28);
    if (id == 0) {
        reply_retcode(reply_port, 32033, 0);
        return;
    }
    pthread_mutex_lock(&g_wlock);
    int ret = sl_tap_find(&g_taps, id) == NULL ? SL_TAP_ERR_NOT_FOUND : 0;
    pthread_mutex_unlock(&g_wlock);
    if (ret != 0) {
        reply_retcode(reply_port, 32033, ret);
        return;
    }
    /* No pointer or key delivery feeds the registry yet, so the flow-control
     * clock stays at zero until the HID path is wired. */
    pthread_mutex_lock(&g_wlock);
    (void)sl_tap_ack(&g_taps, id, seq, 0.0);
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 32033, 0);
}

static void handle_32035(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x18u);
    if (err != 0) {
        reply_retcode(reply_port, 32035, err);
        return;
    }
    pthread_mutex_lock(&g_wlock);
    uint32_t n = sl_tap_count(&g_taps);
    uint32_t bytes = n * SL_TAP_ENTRY_BYTES;
    uint8_t *entries = NULL;
    if (n != 0) {
        entries = (uint8_t *)calloc(n, SL_TAP_ENTRY_BYTES);
        if (entries == NULL) {
            pthread_mutex_unlock(&g_wlock);
            reply_retcode(reply_port, 32035, 1000);
            return;
        }
        (void)sl_tap_list_fill(&g_taps, entries);
    }
    vm_address_t addr = 0;
    vm_size_t alloc = bytes != 0 ? (vm_size_t)round_page(bytes) : 0;
    if (alloc != 0) {
        if (vm_allocate(mach_task_self(), &addr, alloc, VM_FLAGS_ANYWHERE) != KERN_SUCCESS) {
            pthread_mutex_unlock(&g_wlock);
            free(entries);
            reply_retcode(reply_port, 32035, 1000);
            return;
        }
        memcpy((void *)(uintptr_t)addr, entries, bytes);
    }
    pthread_mutex_unlock(&g_wlock);
    free(entries);
    uint8_t msg[0x38];
    memset(msg, 0, sizeof(msg));
    sl_tap_wr32(msg + 0x18, 1);
    msg[0x24] = 1;
    msg[0x25] = 1;
    msg[0x27] = 1;
    sl_tap_wr32(msg + 0x28, bytes);
    msg[0x2c] = 0;
    msg[0x2d] = 1;
    sl_tap_wr32(msg + 0x34, n);
    if (alloc != 0) {
        mach_msg_ool_descriptor_t *d = (mach_msg_ool_descriptor_t *)(msg + 0x1c);
        d->address = (void *)(uintptr_t)addr;
        d->deallocate = 0;
        d->copy = MACH_MSG_VIRTUAL_COPY;
        d->pad1 = 0;
        d->type = MACH_MSG_OOL_DESCRIPTOR;
        d->size = bytes;
    }
    mach_msg_header_t *rh = (mach_msg_header_t *)msg;
    rh->msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0, 0, MACH_MSGH_BITS_COMPLEX);
    rh->msgh_size = sizeof(msg);
    rh->msgh_remote_port = reply_port;
    rh->msgh_local_port = MACH_PORT_NULL;
    rh->msgh_reserved = 0;
    rh->msgh_id = 32135;
    (void)ca_send_mach_reply(rh, sizeof(msg), "W6SKY");
    if (alloc != 0)
        vm_deallocate(mach_task_self(), addr, alloc);
}

static void handle_32036(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x24u);
    if (err != 0) {
        reply_retcode(reply_port, 32036, err);
        return;
    }
    float timeout = 0.0f;
    memcpy(&timeout, (const uint8_t *)h + 0x20, sizeof(timeout));
    pthread_mutex_lock(&g_wlock);
    sl_tap_set_timeout(&g_taps, timeout);
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 32036, 0);
}

static void handle_32037(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x18u);
    if (err != 0) {
        reply_retcode(reply_port, 32037, err);
        return;
    }
    pthread_mutex_lock(&g_wlock);
    float timeout = g_taps.timeout;
    pthread_mutex_unlock(&g_wlock);
    uint32_t bits = 0;
    memcpy(&bits, &timeout, sizeof(bits));
    reply_value_body(reply_port, 32037, 0, bits);
}

static void handle_32040(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x2cu);
    reply_retcode(reply_port, 32040, err != 0 ? err : SL_TAP_ERR_INTERNAL);
}

static void reply_three_u32(mach_port_t reply_port, int req_id, uint32_t a, uint32_t b,
                            uint32_t c) {
    uint8_t body[24];
    sl_wire_fill_value_body(body, 0, a);
    memcpy(body + 16, &b, 4);
    memcpy(body + 20, &c, 4);
    send_simple(reply_port, 0, req_id, 0, (uint32_t *)body, 6, 48);
}

static uint64_t hotkey_req_id(const mach_msg_header_t *h) {
    return sl_hk_rd64((const uint8_t *)h + 0x20);
}

static void handle_30199(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 30199, err);
        return;
    }
    uint32_t key = 0, mods = 0, flags = 0;
    pthread_mutex_lock(&g_wlock);
    int ret = sl_hotkey_get(&g_hotkeys, conn != NULL ? conn->owner_id : 0u, hotkey_req_id(h), &key,
                            &mods, &flags);
    pthread_mutex_unlock(&g_wlock);
    if (ret != 0)
        reply_retcode(reply_port, 30199, ret);
    else
        reply_three_u32(reply_port, 30199, key, mods, flags);
}

static void handle_30200(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x38u);
    if (err != 0) {
        reply_retcode(reply_port, 30200, err);
        return;
    }
    const uint8_t *msg = (const uint8_t *)h;
    pthread_mutex_lock(&g_wlock);
    int ret = sl_hotkey_set(&g_hotkeys, conn != NULL ? conn->owner_id : 0u, hotkey_req_id(h),
                            sl_hk_rd32(msg + 0x28), sl_hk_rd32(msg + 0x2c), sl_hk_rd32(msg + 0x30));
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 30200, ret);
}

static void handle_30201(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 30201, err);
        return;
    }
    pthread_mutex_lock(&g_wlock);
    int enabled =
        sl_hotkey_is_enabled(&g_hotkeys, conn != NULL ? conn->owner_id : 0u, hotkey_req_id(h));
    pthread_mutex_unlock(&g_wlock);
    reply_value_body(reply_port, 30201, 0, (uint32_t)enabled);
}

static void handle_30202(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x2cu);
    if (err != 0) {
        reply_retcode(reply_port, 30202, err);
        return;
    }
    pthread_mutex_lock(&g_wlock);
    int ret = sl_hotkey_set_enabled(&g_hotkeys, conn != NULL ? conn->owner_id : 0u,
                                    hotkey_req_id(h), sl_hk_rd32((const uint8_t *)h + 0x28));
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 30202, ret);
}

static void handle_30203(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 30203, err);
        return;
    }
    pthread_mutex_lock(&g_wlock);
    int ret = sl_hotkey_remove(&g_hotkeys, conn != NULL ? conn->owner_id : 0u, hotkey_req_id(h));
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 30203, ret);
}

static void handle_30209(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x30u);
    if (err != 0) {
        reply_retcode(reply_port, 30209, err);
        return;
    }
    pthread_mutex_lock(&g_wlock);
    int ret = sl_hotkey_sym_option(&g_hotkeys, conn != NULL ? conn->owner_id : 0u, hotkey_req_id(h),
                                   sl_hk_rd32((const uint8_t *)h + 0x28));
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 30209, ret);
}

static void handle_30210(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x24u);
    if (err != 0) {
        reply_retcode(reply_port, 30210, err);
        return;
    }
    pthread_mutex_lock(&g_wlock);
    sl_hotkey_set_mode(&g_hotkeys, conn != NULL ? conn->owner_id : 0u,
                       sl_hk_rd32((const uint8_t *)h + 0x20));
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 30210, 0);
}

static void handle_30211(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x18u);
    if (err != 0) {
        reply_retcode(reply_port, 30211, err);
        return;
    }
    pthread_mutex_lock(&g_wlock);
    uint32_t mode = sl_hotkey_get_mode(&g_hotkeys, conn != NULL ? conn->owner_id : 0u);
    pthread_mutex_unlock(&g_wlock);
    reply_value_body(reply_port, 30211, 0, mode);
}

static void handle_30229(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 30229, err);
        return;
    }
    uint32_t type = 6;
    pthread_mutex_lock(&g_wlock);
    (void)sl_hotkey_get_type(&g_hotkeys, conn != NULL ? conn->owner_id : 0u, hotkey_req_id(h),
                             &type);
    pthread_mutex_unlock(&g_wlock);
    reply_value_body(reply_port, 30229, 0, type);
}

static void handle_30230(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x2cu);
    if (err != 0) {
        reply_retcode(reply_port, 30230, err);
        return;
    }
    pthread_mutex_lock(&g_wlock);
    int ret = sl_hotkey_set_type(&g_hotkeys, conn != NULL ? conn->owner_id : 0u, hotkey_req_id(h),
                                 sl_hk_rd32((const uint8_t *)h + 0x28));
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 30230, ret);
}

static void handle_32011(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x24u);
    if (err != 0) {
        reply_retcode(reply_port, 32011, err);
        return;
    }
    uint32_t key = 0, mods = 0, flags = 0;
    pthread_mutex_lock(&g_wlock);
    int ret =
        sl_hotkey_sym_value(&g_hotkeys, sl_hk_rd32((const uint8_t *)h + 0x20), &key, &mods, &flags);
    pthread_mutex_unlock(&g_wlock);
    if (ret != 0)
        reply_retcode(reply_port, 32011, ret);
    else
        reply_three_u32(reply_port, 32011, key, mods, flags);
}

static void handle_32012(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x30u);
    if (err != 0) {
        reply_retcode(reply_port, 32012, err);
        return;
    }
    const uint8_t *msg = (const uint8_t *)h;
    pthread_mutex_lock(&g_wlock);
    int ret = sl_hotkey_sym_set_value(&g_hotkeys, sl_hk_rd32(msg + 0x20), sl_hk_rd32(msg + 0x24),
                                      sl_hk_rd32(msg + 0x28), sl_hk_rd32(msg + 0x2c));
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 32012, ret);
}

static void handle_32013(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x24u);
    if (err != 0) {
        reply_retcode(reply_port, 32013, err);
        return;
    }
    pthread_mutex_lock(&g_wlock);
    int enabled = sl_hotkey_sym_is_enabled(&g_hotkeys, sl_hk_rd32((const uint8_t *)h + 0x20));
    pthread_mutex_unlock(&g_wlock);
    reply_value_body(reply_port, 32013, 0, (uint32_t)enabled);
}

static void handle_32014(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 32014, err);
        return;
    }
    pthread_mutex_lock(&g_wlock);
    int ret = sl_hotkey_sym_set_enabled(&g_hotkeys, sl_hk_rd32((const uint8_t *)h + 0x20),
                                        sl_hk_rd32((const uint8_t *)h + 0x24));
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 32014, ret);
}

static void handle_30379(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    sl_notify_interests_t list;
    int err = sl_notify_parse_conn((const uint8_t *)h, h->msgh_size, h->msgh_bits, &list);
    if (err == 0 && conn != NULL) {
        pthread_mutex_lock(&g_wlock);
        conn->conn_notify = list;
        pthread_mutex_unlock(&g_wlock);
    }
    reply_retcode(reply_port, 30379, err);
}

static void handle_30378(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    sl_notify_interests_t list;
    int err = sl_notify_parse_proc((const uint8_t *)h, h->msgh_size, h->msgh_bits, &list);
    if (err == 0 && conn != NULL) {
        pthread_mutex_lock(&g_wlock);
        conn->proc_notify = list;
        pthread_mutex_unlock(&g_wlock);
    }
    reply_retcode(reply_port, 30378, err);
}

static void handle_30217(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x38u);
    if (err != 0) {
        reply_retcode(reply_port, 30217, err);
        return;
    }
    uint32_t *w = (uint32_t *)h;
    uint32_t style = w[8], flags = w[9], wid = w[10];
    float options[3];
    memcpy(options, &w[11], sizeof(options));
    uint32_t owner = conn != NULL ? conn->owner_id : 0u;
    uint32_t id = 0;
    int ret = 0;
    pthread_mutex_lock(&g_wlock);
    struct swin *s = wid != 0 ? swin_find(wid) : NULL;
    if (wid != 0 && s == NULL)
        ret = 1001;
    else if (wid != 0 && !swin_conn_has_rights(s, conn))
        ret = 1002;
    if (ret == 0)
        ret = sl_transition_new(&g_transitions, owner, style, flags, wid, options,
                                (double)sky_mono_ns() / 1e9, &id);
    pthread_mutex_unlock(&g_wlock);
    if (ret != 0)
        reply_retcode(reply_port, 30217, ret);
    else
        reply_value_body(reply_port, 30217, 0, id);
}

static void handle_30218(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 30218, err);
        return;
    }
    uint32_t *w = (uint32_t *)h;
    float duration = 0.0f;
    memcpy(&duration, &w[9], sizeof(duration));
    pthread_mutex_lock(&g_wlock);
    int ret = sl_transition_invoke(&g_transitions, w[8], duration, (double)sky_mono_ns() / 1e9);
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 30218, ret);
}

static void handle_30219(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x24u);
    if (err != 0) {
        reply_retcode(reply_port, 30219, err);
        return;
    }
    uint32_t *w = (uint32_t *)h;
    pthread_mutex_lock(&g_wlock);
    int ret = sl_transition_release(&g_transitions, w[8]);
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 30219, ret);
}

static void handle_30006(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    uint32_t *w = (uint32_t *)h;
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 44u);
    if (err != 0) {
        if (reply_port != MACH_PORT_NULL)
            reply_retcode(reply_port, 30006, err);
        return;
    }
    int dirty = 0;
    int ret = SL_WIRE_ERR_FAILURE;
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(w[8]);
    if (swin_conn_has_rights(s, conn)) {
        ret = 0;
        int nx = (int)w[9];
        int ny = sls_clamp_win_y((int32_t)w[10], s->w, s->h, s->titled, s->menubar_extra, s->level);
        if (nx != s->x || ny != s->y) {
            int32_t ox = s->x, oy = s->y;
            s->x = nx;
            s->y = ny;
            if (s->onscreen && s->surface != NULL) {
                mark_win_move_dirty_locked(s, ox, oy, s->w, s->h);
                dirty = 1;
            }
        }
    }
    pthread_mutex_unlock(&g_wlock);
    if (dirty)
        ca_damage_notify();
    if (reply_port != MACH_PORT_NULL)
        reply_retcode(reply_port, 30006, ret);
}

static void handle_30242(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    uint32_t *req = (uint32_t *)h;
    int32_t err = sl_wire_shape_error(h->msgh_bits, h->msgh_size, req[6], req[9], req[10], req[13],
                                      req[14], req[20], req[21]);
    if (err != 0) {
        reply_retcode(reply_port, 30242, err);
        return;
    }
    int x, y, w, ht;
    if (!region_from_msg(h, &x, &y, &w, &ht)) {
        reply_retcode(reply_port, 30242, SL_WIRE_ERR_BAD_ARGS);
        return;
    }
    uint32_t wid;
    int dirty = 0;
    /* Two OOL descriptors precede the inline 0,1,wid,offx,offy,0x24,0. */
    memcpy(&wid, (uint32_t *)h + 17, sizeof(wid));
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(wid);
    if (s != NULL && w > 0 && ht > 0 && swin_conn_has_rights(s, conn)) {
        y = sls_clamp_win_y(y, w, ht, s->titled, s->menubar_extra, s->level);
        if (s->x != x || s->y != y || s->w != w || s->h != ht) {
            int32_t ox = s->x, oy = s->y, ow = s->w, oh = s->h;
            sls_arm_resize_blit_for_shape_locked(s, w, ht);
            s->x = x;
            s->y = y;
            s->w = w;
            s->h = ht;
            if (s->onscreen && s->surface != NULL) {
                mark_win_move_dirty_locked(s, ox, oy, ow, oh);
                dirty = 1;
            }
        }
    }
    pthread_mutex_unlock(&g_wlock);
    if (dirty)
        ca_damage_notify();
    reply_retcode(reply_port, 30242, 0);
}

static void handle_30010(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 44u);
    if (err != 0) {
        reply_retcode(reply_port, 30010, err);
        return;
    }
    uint32_t wid = 0, other_wid = 0;
    int32_t place = 0;
    memcpy(&wid, (uint32_t *)h + 8, sizeof(wid));
    memcpy(&place, (uint32_t *)h + 9, sizeof(place));
    memcpy(&other_wid, (uint32_t *)h + 10, sizeof(other_wid));
    int dirty = 0;
    IOSurfaceRef drop_prev = NULL;
    uint32_t dismissed_grab_wid = 0u;
    uint32_t dismissed_grab_reason = CA_GRAB_DISMISS_NONE;
    pthread_mutex_lock(&g_wlock);
    sls_winlist_snapshot_t wl_before, wl_after;
    wm_winlist_snapshot_locked(&wl_before);
    struct swin *s = swin_find(wid);
    int ret = swin_conn_has_rights(s, conn) ? 0 : SL_WIRE_ERR_FAILURE;
    if (ret == 0) {
        uint32_t old_fwid = g_focused_wid;
        if (place == 0 || place == 2) {
            /* kCGSOrderOut (macOS 0, legacy 2) */
            int helper_close = sl_focus_close_is_helper(s->wid, g_key_wid, s->titled, s->level);
            if (s->onscreen && s->surface != NULL) {
                mark_win_dirty_locked(s);
                dirty = 1;
            }
            s->onscreen = 0;
            s->hidden_by_app = 0;
            if (s->prev_surface != NULL) {
                drop_prev = s->prev_surface;
                s->prev_surface = NULL;
            }
            if (g_resize_wid == s->wid) {
                s->live_resizing = 0;
                s->resize_blit_latched = 0;
            }
            wm_clear_window_pointer_state_locked(s->wid);
            if (sls_modal_grab_on_window_hidden(&g_modal_grab, s->wid, &dismissed_grab_wid)) {
                g_modal_grab_conn = NULL;
                dismissed_grab_reason = CA_GRAB_DISMISS_WINDOW_CLOSED;
            }
            if (helper_close) {
                struct swin *kw = g_key_wid ? swin_find(g_key_wid) : NULL;
                struct swin *ofw = old_fwid ? swin_find(old_fwid) : NULL;
                struct swin *shield = wm_active_shield_locked();
                int kw_usable = kw != NULL && kw->conn == s->conn &&
                                sl_focus_win_key_usable(kw->used, kw->onscreen, kw->surface != NULL,
                                                        kw->menubar_extra, kw->level,
                                                        kw->closed_by_wm, kw->minimized);
                sl_focus_plan_t plan = sl_focus_plan_helper_close(
                    old_fwid, s->wid, (sl_focus_owner_t)(uintptr_t)s->conn,
                    ofw != NULL ? (sl_focus_owner_t)(uintptr_t)ofw->conn : 0,
                    shield != NULL ? shield->wid : 0u, g_key_wid,
                    kw != NULL ? (sl_focus_owner_t)(uintptr_t)kw->conn : 0, kw_usable);
                if (plan.action == SL_FOCUS_SET)
                    g_focused_wid = plan.focus_wid;
                else if (plan.action == SL_FOCUS_RECOMPUTE)
                    wm_recompute_focus_locked();
                sls_pointer_note_focus_locked();
            } else {
                wm_recompute_focus_locked();
                if (g_key_wid == s->wid)
                    g_key_wid = g_focused_wid;
            }
            mark_focus_transition_locked(old_fwid, g_focused_wid);
            if (old_fwid != g_focused_wid)
                dirty = 1;
        } else if (place == 1) {
            /* kCGSOrderAbove / orderFront (P2-LIVE-60: never unminimize implicitly) */
            if (s->minimized && !sls_order_should_unminimize(s->minimized, place, 0)) {
                s->minimized = 1;
                s->onscreen = 0;
            } else if (s->conn != NULL && s->conn->app_hidden &&
                       s->level < CA_SHIELDING_WINDOW_LEVEL) {
                /* Hidden applications cannot put ordinary windows on screen
                 * until shown, but a shield window must still be displayable. */
                s->closed_by_wm = 0;
                s->hidden_by_app = 1;
                s->onscreen = 0;
            } else {
                s->closed_by_wm = 0;
                s->hidden_by_app = 0;
                struct swin *other = other_wid ? swin_find(other_wid) : NULL;
                if (other != NULL && other != s) {
                    uint64_t target_z = other->z_order + 1;
                    for (int i = 0; i < MAX_WIN; i++) {
                        if (g_wins[i].used && &g_wins[i] != s && g_wins[i].z_order >= target_z) {
                            g_wins[i].z_order++;
                            if (g_wins[i].z_order >= g_next_z)
                                g_next_z = g_wins[i].z_order + 1;
                        }
                    }
                    s->z_order = target_z;
                    if (s->z_order >= g_next_z)
                        g_next_z = s->z_order + 1;
                } else {
                    wm_raise_app_windows_locked(s);
                }
                s->onscreen = 1;
                if (s->level >= CA_SHIELDING_WINDOW_LEVEL) {
                    wm_on_shield_activated_locked(&dismissed_grab_wid);
                    if (dismissed_grab_wid != 0u)
                        dismissed_grab_reason = CA_GRAB_DISMISS_SHIELD;
                }
                if (other == NULL || s->titled)
                    wm_apply_order_focus_locked(s, old_fwid);
                if (s->surface != NULL) {
                    mark_win_dirty_locked(s);
                    dirty = 1;
                }
                mark_focus_transition_locked(old_fwid, g_focused_wid);
                if (old_fwid != g_focused_wid)
                    dirty = 1;
                fprintf(stderr, "W7SKY wm show wid=%u place=1\n", s->wid);
            }
        } else if (place == -1) {
            /* kCGSOrderBelow / orderBack (P2-LIVE-60: never unminimize implicitly) */
            if (!s->minimized && s->conn != NULL && s->conn->app_hidden &&
                s->level < CA_SHIELDING_WINDOW_LEVEL) {
                s->hidden_by_app = 1;
                s->onscreen = 0;
            } else if (!s->minimized) {
                s->onscreen = 1;
                s->hidden_by_app = 0;
                struct swin *other = other_wid ? swin_find(other_wid) : NULL;
                if (other != NULL && other != s) {
                    uint64_t target_z = other->z_order;
                    for (int i = 0; i < MAX_WIN; i++) {
                        if (g_wins[i].used && &g_wins[i] != s && g_wins[i].z_order >= target_z) {
                            g_wins[i].z_order++;
                            if (g_wins[i].z_order >= g_next_z)
                                g_next_z = g_wins[i].z_order + 1;
                        }
                    }
                    s->z_order = target_z;
                } else {
                    for (int i = 0; i < MAX_WIN; i++) {
                        if (g_wins[i].used && &g_wins[i] != s) {
                            g_wins[i].z_order++;
                            if (g_wins[i].z_order >= g_next_z)
                                g_next_z = g_wins[i].z_order + 1;
                        }
                    }
                    s->z_order = 1;
                }
                if (other == NULL || s->titled)
                    wm_apply_order_focus_locked(s, old_fwid);
                if (s->surface != NULL) {
                    mark_win_dirty_locked(s);
                    dirty = 1;
                }
                mark_focus_transition_locked(old_fwid, g_focused_wid);
                if (old_fwid != g_focused_wid)
                    dirty = 1;
            }
        }
    }
    wm_winlist_snapshot_locked(&wl_after);
    int pub_focus = sls_focus_notify_needed_locked();
    int pub_shield = sls_shield_notify_needed_locked();
    int pub_winlist = sls_winlist_snapshot_changed(&wl_before, &wl_after);
    pthread_mutex_unlock(&g_wlock);
    if (pub_focus)
        sls_focus_notify_publish();
    if (pub_shield)
        sls_shield_notify_publish();
    if (pub_winlist)
        sls_window_list_notify_publish();
    if (dismissed_grab_wid != 0u)
        sls_modal_grab_notify_dismissed(dismissed_grab_wid, dismissed_grab_reason);
    if (drop_prev != NULL)
        release_win_surface(drop_prev);
    if (dirty)
        ca_damage_notify();
    reply_retcode(reply_port, 30010, ret);
}

static void handle_30011(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    uint32_t *w = (uint32_t *)h;
    uint32_t size = h->msgh_size;
    int32_t err = 0;
    if (h->msgh_bits & MACH_MSGH_BITS_COMPLEX)
        err = SL_WIRE_ERR_BAD_ARGS;
    else if (size < 0x24u)
        err = SL_WIRE_ERR_BAD_ARGS;
    uint32_t n = 0, m = 0, k = 0;
    if (err == 0) {
        n = w[8];
        if (n > 0x400u)
            err = SL_WIRE_ERR_BAD_ARGS;
    }
    if (err == 0 && size < 0x28u + 4u * n)
        err = SL_WIRE_ERR_BAD_ARGS;
    if (err == 0) {
        m = w[9 + n];
        if (m > 0x400u)
            err = SL_WIRE_ERR_BAD_ARGS;
    }
    if (err == 0 && size < 0x2cu + 4u * (n + m))
        err = SL_WIRE_ERR_BAD_ARGS;
    if (err == 0) {
        k = w[10 + n + m];
        if (k > 0x400u)
            err = SL_WIRE_ERR_BAD_ARGS;
    }
    if (err == 0 && size != 0x2cu + 4u * (n + m + k))
        err = SL_WIRE_ERR_BAD_ARGS;
    if (err != 0) {
        reply_retcode(reply_port, 30011, err);
        return;
    }
    if (n == 0 || n != m || n != k) {
        reply_retcode(reply_port, 30011, SL_WIRE_ERR_FAILURE);
        return;
    }
    const uint32_t *ids = &w[9];
    const uint32_t *ops = &w[10 + n];
    const uint32_t *rels = &w[11 + n + m];
    int ok = 1;
    pthread_mutex_lock(&g_wlock);
    for (uint32_t i = 0; i < n; i++) {
        struct swin *s = swin_find(ids[i]);
        if (!swin_conn_has_rights(s, conn)) {
            ok = 0;
            break;
        }
    }
    pthread_mutex_unlock(&g_wlock);
    if (!ok) {
        reply_retcode(reply_port, 30011, SL_WIRE_ERR_FAILURE);
        return;
    }
    for (uint32_t i = 0; i < n; i++) {
        uint8_t mbuf[44];
        memset(mbuf, 0, sizeof(mbuf));
        mach_msg_header_t *mh = (mach_msg_header_t *)mbuf;
        uint32_t *mw = (uint32_t *)mbuf;
        mh->msgh_bits = 0;
        mh->msgh_size = 44;
        mw[8] = ids[i];
        mw[9] = ops[i];
        mw[10] = rels[i];
        handle_30010(MACH_PORT_NULL, mh, conn);
    }
    reply_retcode(reply_port, 30011, 0);
}

static void handle_30014(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x38u);
    if (err != 0) {
        reply_retcode(reply_port, 30014, err);
        return;
    }
    uint32_t *w = (uint32_t *)h;
    uint32_t anchor_wid = w[8];
    int32_t option = (int32_t)w[9];
    int32_t px = (int32_t)w[10];
    int32_t py = (int32_t)w[11];
    uint32_t out_wid = 0, out_owner = 0;
    int32_t lx = 0, ly = 0;
    pthread_mutex_lock(&g_wlock);
    struct swin *anchor = anchor_wid != 0u ? swin_find(anchor_wid) : NULL;
    int anchor_ok = (anchor != NULL && anchor->used && anchor->onscreen && !anchor->closed_by_wm);
    struct swin *s = NULL;
    for (int i = 0; i < MAX_WIN; i++) {
        struct swin *w = &g_wins[i];
        if (!w->used || !w->onscreen || w->minimized || w->closed_by_wm || w->ignores_mouse_events)
            continue;
        if (!sls_window_input_rect_contains(px, py, w->x, w->y, w->has_input_rect, w->input_x,
                                            w->input_y, w->input_w, w->input_h))
            continue;
        if (px < w->x || py < w->y || px >= w->x + w->w || py >= w->y + w->h)
            continue;
        if (anchor_ok) {
            int w_above = (w->level > anchor->level) ||
                          (w->level == anchor->level && w->z_order > anchor->z_order);
            int w_at = (w == anchor);
            if (option == -1) {
                if (w_at || w_above)
                    continue;
            } else if (w_above) {
                continue;
            }
        }
        if (s == NULL || w->level > s->level || (w->level == s->level && w->z_order > s->z_order))
            s = w;
    }
    if (s != NULL) {
        out_wid = s->wid;
        out_owner = (s->conn != NULL) ? s->conn->owner_id : 0u;
        lx = px - s->x;
        ly = py - s->y;
    }
    pthread_mutex_unlock(&g_wlock);
    uint32_t words[7] = {0u, 1u, 0u, (uint32_t)lx, (uint32_t)ly, out_wid, out_owner};
    send_simple(reply_port, 0, 30014, 0, words, 7, 52);
}

static void handle_30051(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 30051, err);
        return;
    }
    uint32_t *w = (uint32_t *)h;
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(w[8]);
    if (s != NULL && swin_conn_has_rights(s, conn))
        s->event_mask = (int32_t)w[9];
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 30051, 0);
}

static void handle_30052(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x24u);
    if (err != 0) {
        reply_retcode(reply_port, 30052, err);
        return;
    }
    uint32_t wid = ((uint32_t *)h)[8];
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(wid);
    uint32_t mask = (s != NULL) ? (uint32_t)s->event_mask : 0u;
    pthread_mutex_unlock(&g_wlock);
    reply_value_body(reply_port, 30052, 0, mask);
}

static void handle_30063(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x24u);
    if (err != 0) {
        reply_retcode(reply_port, 30063, err);
        return;
    }
    uint32_t cid = ((uint32_t *)h)[8];
    uint32_t count = 0;
    pthread_mutex_lock(&g_wlock);
    for (int i = 0; i < MAX_WIN; i++) {
        struct swin *w = &g_wins[i];
        if (!w->used)
            continue;
        if (cid == 0u) {
            count++;
        } else if (w->conn != NULL && w->conn->owner_id == cid) {
            count++;
        }
    }
    pthread_mutex_unlock(&g_wlock);
    reply_value_body(reply_port, 30063, 0, count);
}

static void handle_30068(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x24u);
    if (err != 0) {
        reply_retcode(reply_port, 30068, err);
        return;
    }
    uint32_t cid = ((uint32_t *)h)[8];
    uint32_t count = 0;
    pthread_mutex_lock(&g_wlock);
    for (int i = 0; i < MAX_WIN; i++) {
        struct swin *w = &g_wins[i];
        if (!w->used || !w->onscreen)
            continue;
        if (cid == 0u || (w->conn != NULL && w->conn->owner_id == cid))
            count++;
    }
    pthread_mutex_unlock(&g_wlock);
    reply_value_body(reply_port, 30068, 0, count);
}

static void handle_30070(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x24u);
    if (err != 0) {
        reply_retcode(reply_port, 30070, err);
        return;
    }
    uint32_t wid = ((uint32_t *)h)[8];
    int32_t ret = SL_WIRE_ERR_FAILURE;
    uint32_t owner = 0, rights = 0;
    pthread_mutex_lock(&g_wlock);
    struct sconn *c = msg_conn_locked(h, conn);
    struct swin *s = swin_find(wid);
    if (c != NULL && s != NULL) {
        owner = (s->conn != NULL) ? s->conn->owner_id : 0u;
        rights = swin_conn_has_rights(s, c) ? 0x30007u : 0u;
        ret = 0;
    }
    pthread_mutex_unlock(&g_wlock);
    if (ret != 0) {
        reply_retcode(reply_port, 30070, ret);
        return;
    }
    uint32_t words[6] = {0u, 1u, 0u, owner, rights, 0u};
    send_simple(reply_port, 0, 30070, 0, words, 6, 48);
}

static void handle_30090(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x24u);
    if (err != 0) {
        reply_retcode(reply_port, 30090, err);
        return;
    }
    uint32_t wid = ((uint32_t *)h)[8];
    int32_t ret = 0;
    uint32_t sid = 0;
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(wid);
    if (!swin_conn_has_rights(s, conn)) {
        ret = SL_WIRE_ERR_FAILURE;
    } else {
        struct ssurf *sf = ssurf_alloc_locked(wid);
        if (sf == NULL)
            ret = SL_WIRE_ERR_FAILURE;
        else
            sid = sf->sid;
    }
    pthread_mutex_unlock(&g_wlock);
    if (ret != 0)
        reply_retcode(reply_port, 30090, ret);
    else
        reply_value_body(reply_port, 30090, 0, sid);
}

static void handle_30091(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 30091, err);
        return;
    }
    uint32_t *w = (uint32_t *)h;
    uint32_t wid = w[8], sid = w[9];
    int32_t ret = 0;
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(wid);
    if (!swin_conn_has_rights(s, conn)) {
        ret = SL_WIRE_ERR_FAILURE;
    } else {
        struct ssurf *sf = ssurf_find_locked(wid, sid);
        if (sf != NULL)
            sf->used = 0;
    }
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 30091, ret);
}

static void handle_30093(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x34u);
    if (err != 0) {
        reply_retcode(reply_port, 30093, err);
        return;
    }
    uint32_t *w = (uint32_t *)h;
    uint32_t wid = w[8], sid = w[9];
    int32_t kind = (int32_t)w[10];
    uint32_t a = w[11], b = w[12];
    int32_t ret = 0;
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(wid);
    if (!swin_conn_has_rights(s, conn)) {
        ret = SL_WIRE_ERR_FAILURE;
    } else {
        struct ssurf *sf = ssurf_find_locked(wid, sid);
        if (sf == NULL) {
            ret = SL_WIRE_ERR_ILLEGAL_ARG;
        } else if (kind == 0) {
            sf->kind = 0;
            sf->a = 0;
            sf->b = 0;
        } else if (kind == 1) {
            if (sf->kind == 1 && sf->a == a && sf->b == b) {
                ret = 0;
            } else {
                sf->kind = 0;
                sf->a = 0;
                sf->b = 0;
                struct swin *src = swin_find(b);
                if (src == NULL) {
                    ret = SL_WIRE_ERR_ILLEGAL_ARG;
                } else if (src->window_type != 2) {
                    ret = 1004;
                } else {
                    sf->kind = 1;
                    sf->a = a;
                    sf->b = b;
                }
            }
        } else if (kind == 2) {
            sf->kind = 0;
            sf->a = 0;
            sf->b = 0;
            if (b >= 0x20u) {
                ret = SL_WIRE_ERR_ILLEGAL_ARG;
            } else {
                sf->kind = 2;
                sf->a = a;
                sf->b = b;
            }
        } else if (kind == 3) {
            ret = SL_WIRE_ERR_ILLEGAL_ARG;
        } else if (kind == 4) {
            sf->kind = 4;
            sf->a = a;
            sf->b = b;
        } else {
            ret = 0;
        }
    }
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 30093, ret);
}

static void handle_30097(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = 0;
    uint32_t *w = (uint32_t *)h;
    const uint8_t *msg = (const uint8_t *)h;
    if (!(h->msgh_bits & MACH_MSGH_BITS_COMPLEX) || h->msgh_size != 0x48u || w[6] != 1u) {
        err = SL_WIRE_ERR_BAD_ARGS;
    } else if (msg[0x27] != 1u) {
        err = SL_WIRE_ERR_BAD_TYPE;
    } else {
        uint32_t desc_size = 0, reg_size = 0;
        memcpy(&desc_size, msg + 0x28, sizeof(desc_size));
        memcpy(&reg_size, msg + 0x44, sizeof(reg_size));
        if (desc_size != reg_size)
            err = SL_WIRE_ERR_BAD_TYPE;
    }
    if (err != 0) {
        reply_retcode(reply_port, 30097, err);
        return;
    }
    uint32_t wid = w[13], sid = w[14];
    uint32_t tag = w[16], reg_size = w[17];
    uint64_t addr = 0;
    memcpy(&addr, msg + 0x1c, sizeof(addr));
    int32_t ret = 0;
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(wid);
    if (s == NULL) {
        ret = SL_WIRE_ERR_FAILURE;
    } else {
        int region_ok = 1;
        if (reg_size != 0u) {
            int32_t bounds[4];
            if (addr == 0 ||
                !sl_region_wire_parse((const void *)(uintptr_t)addr, reg_size, NULL, NULL, bounds))
                region_ok = 0;
        }
        if (!region_ok) {
            ret = SL_WIRE_ERR_FAILURE;
        } else {
            struct ssurf *sf = ssurf_find_locked(wid, sid);
            if (sf == NULL)
                ret = SL_WIRE_ERR_ILLEGAL_ARG;
            else
                sf->tag = tag;
        }
    }
    pthread_mutex_unlock(&g_wlock);
    (void)conn;
    reply_retcode(reply_port, 30097, ret);
}

static void handle_30109(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 30109, err);
        return;
    }
    uint32_t *w = (uint32_t *)h;
    uint32_t wid = w[8], sid = w[9];
    int32_t ret = SL_WIRE_ERR_FAILURE;
    int32_t kind = 0;
    uint32_t a = 0, b = 0;
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(wid);
    if (s != NULL) {
        struct ssurf *sf = ssurf_find_locked(wid, sid);
        if (sf != NULL) {
            kind = sf->kind;
            a = sf->a;
            b = sf->b;
            ret = 0;
        }
    }
    pthread_mutex_unlock(&g_wlock);
    if (ret != 0) {
        reply_retcode(reply_port, 30109, ret);
        return;
    }
    uint32_t words[6] = {0u, 1u, 0u, (uint32_t)kind, a, b};
    send_simple(reply_port, 0, 30109, 0, words, 6, 48);
}

static void handle_30121(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    uint32_t *w = (uint32_t *)h;
    int32_t err = 0;
    if (h->msgh_bits & MACH_MSGH_BITS_COMPLEX)
        err = SL_WIRE_ERR_BAD_ARGS;
    else if (h->msgh_size < 0x38u)
        err = SL_WIRE_ERR_BAD_ARGS;
    if (err == 0) {
        uint32_t rlen = w[13];
        if (rlen > 0x4000u || h->msgh_size != 0x38u + ((rlen + 3u) & ~3u))
            err = SL_WIRE_ERR_BAD_ARGS;
    }
    if (err != 0) {
        reply_retcode(reply_port, 30121, err);
        return;
    }
    int32_t ret = 0;
    pthread_mutex_lock(&g_wlock);
    struct sconn *c = msg_conn_locked(h, conn);
    pthread_mutex_unlock(&g_wlock);
    if (c == NULL) {
        ret = 1002;
    } else {
        ret = sl_post_event_record_valid((const uint8_t *)h + 0x38, w[13]);
    }
    reply_retcode(reply_port, 30121, ret);
}

static void handle_30136(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 30136, err);
        return;
    }
    const uint8_t *msg = (const uint8_t *)h;
    uint32_t options = ((uint32_t *)h)[9];
    int release = msg[0x20] == 1u;
    pthread_mutex_lock(&g_wlock);
    struct sconn *c = msg_conn_locked(h, conn);
    int32_t ret = release ? kf_release_locked(c, 0) : kf_steal_locked(c, options, NULL);
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 30136, ret);
}

static void handle_30137(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x24u);
    if (err != 0) {
        reply_retcode(reply_port, 30137, err);
        return;
    }
    uint32_t options = ((uint32_t *)h)[8];
    int32_t theft_id = 0;
    pthread_mutex_lock(&g_wlock);
    struct sconn *c = msg_conn_locked(h, conn);
    int32_t ret = kf_steal_locked(c, options, &theft_id);
    pthread_mutex_unlock(&g_wlock);
    if (ret != 0) {
        reply_retcode(reply_port, 30137, ret);
        return;
    }
    uint32_t words[4] = {0u, 1u, 0u, (uint32_t)theft_id};
    send_simple(reply_port, 0, 30137, 0, words, 4, 40);
}

static void handle_30138(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x24u);
    if (err != 0) {
        reply_retcode(reply_port, 30138, err);
        return;
    }
    int32_t theft_id = (int32_t)((uint32_t *)h)[8];
    pthread_mutex_lock(&g_wlock);
    struct sconn *c = msg_conn_locked(h, conn);
    int32_t ret = kf_release_locked(c, theft_id);
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 30138, ret);
}

static void handle_30139(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x18u);
    if (err != 0) {
        reply_retcode(reply_port, 30139, err);
        return;
    }
    pthread_mutex_lock(&g_wlock);
    int stolen = (g_kf_head != NULL);
    struct sconn *c = stolen ? kf_node_conn_locked(g_kf_head) : kf_frontmost_locked();
    uint32_t psn_lo = 0u;
    if (c != NULL)
        psn_lo = (c->pid > 0) ? (uint32_t)c->pid : c->owner_id;
    int found = (c != NULL);
    pthread_mutex_unlock(&g_wlock);
    if (!found) {
        reply_retcode(reply_port, 30139, -600);
        return;
    }
    uint32_t body[6];
    memset(body, 0, sizeof(body));
    sl_wire_body_header((uint8_t *)body, 0);
    body[3] = 0u;
    body[4] = psn_lo;
    ((uint8_t *)body)[20] = stolen ? 0u : 1u;
    send_simple(reply_port, 0, 30139, 0, body, 6, 48);
}

static void handle_30140(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x18u);
    if (err != 0) {
        reply_retcode(reply_port, 30140, err);
        return;
    }
    pthread_mutex_lock(&g_wlock);
    struct sconn *c = kf_typing_conn_locked();
    uint32_t pid = (c != NULL) ? (uint32_t)c->pid : 0u;
    int found = (c != NULL);
    pthread_mutex_unlock(&g_wlock);
    if (!found)
        reply_retcode(reply_port, 30140, -600);
    else
        reply_value_body(reply_port, 30140, 0, pid);
}

static void handle_32000(mach_port_t reply_port, mach_msg_header_t *h) {
    uint32_t *w = (uint32_t *)h;
    uint32_t size = h->msgh_size;
    const uint8_t *msg = (const uint8_t *)h;
    int32_t err = 0;
    if (!(h->msgh_bits & MACH_MSGH_BITS_COMPLEX) || w[6] != 2u || size < 0x54u || size > 0x454u)
        err = SL_WIRE_ERR_BAD_ARGS;
    if (err == 0) {
        uint16_t d1 = 0, d2 = 0;
        memcpy(&d1, msg + 0x26, sizeof(d1));
        memcpy(&d2, msg + 0x32, sizeof(d2));
        if (d1 != 0x0011u || d2 != 0x0011u)
            err = SL_WIRE_ERR_BAD_TYPE;
    }
    uint32_t name_len = 0, padded = 0;
    if (err == 0) {
        name_len = w[16];
        if (name_len > 0x400u) {
            err = SL_WIRE_ERR_BAD_ARGS;
        } else {
            padded = (name_len + 3u) & ~3u;
            if (size - 0x54u < name_len || size != padded + 0x54u)
                err = SL_WIRE_ERR_BAD_ARGS;
        }
    }
    if (err == 0) {
        size_t scan = (size > 0x444u ? 0x444u : size) - 0x44u;
        if (memchr(msg + 0x44, 0, scan) == NULL)
            err = SL_WIRE_ERR_BAD_ARGS;
    }
    if (err != 0) {
        reply_retcode(reply_port, 32000, err);
        return;
    }
    struct sconn *nc = (struct sconn *)calloc(1, sizeof(*nc));
    if (nc == NULL) {
        reply_retcode(reply_port, 32000, 1000);
        return;
    }
    nc->refcnt = 1;
    nc->activation_policy = -1;
    mach_port_t p0 = new_conn_port();
    mach_port_t memp = make_conn_shmem_port();
    if (p0 == MACH_PORT_NULL || memp == MACH_PORT_NULL) {
        if (p0 != MACH_PORT_NULL)
            mach_port_mod_refs(mach_task_self(), p0, MACH_PORT_RIGHT_RECEIVE, -1);
        if (memp != MACH_PORT_NULL)
            mach_port_deallocate(mach_task_self(), memp);
        free(nc);
        reply_retcode(reply_port, 32000, 1000);
        return;
    }
    pid_t sender_pid = extract_sender_pid(h);
    uint32_t sender_ver = extract_sender_pidversion(h);
    mach_port_t req_a = w[7];
    pthread_mutex_lock(&g_wlock);
    nc->owner_id = g_next_owner_id++;
    nc->port[0] = p0;
    resolve_conn_identity_locked(nc, sender_pid, sender_ver);
    if (name_len != 0u && nc->app_name[0] == '\0') {
        size_t n = name_len < CA_TITLE_MAX - 1 ? name_len : CA_TITLE_MAX - 1;
        memcpy(nc->app_name, msg + 0x44, n);
        nc->app_name[n] = '\0';
    }
    if (req_a != MACH_PORT_NULL &&
        mach_port_mod_refs(mach_task_self(), req_a, MACH_PORT_RIGHT_SEND, 1) == KERN_SUCCESS)
        nc->client[0] = req_a;
    nc->next = g_conns;
    g_conns = nc;
    pthread_mutex_unlock(&g_wlock);
    mach_port_t notify = MACH_PORT_NULL;
    int cleanup_armed = 0;
    mach_port_t prev = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &notify) == KERN_SUCCESS &&
        mach_port_insert_right(mach_task_self(), notify, notify, MACH_MSG_TYPE_MAKE_SEND) ==
            KERN_SUCCESS &&
        mach_port_request_notification(mach_task_self(), p0, MACH_NOTIFY_NO_SENDERS, 1, notify,
                                       MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev) == KERN_SUCCESS) {
        if (nc->client[0] != MACH_PORT_NULL) {
            mach_port_t prev_dn = MACH_PORT_NULL;
            (void)mach_port_request_notification(mach_task_self(), nc->client[0],
                                                 MACH_NOTIFY_DEAD_NAME, 0, notify,
                                                 MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev_dn);
            if (prev_dn != MACH_PORT_NULL)
                mach_port_deallocate(mach_task_self(), prev_dn);
        }
        pthread_t th;
        struct cleanup_arg *ca = malloc(sizeof(*ca));
        if (ca != NULL) {
            sconn_retain(nc);
            ca->conn = nc;
            ca->notify = notify;
            if (pthread_create(&th, NULL, cleanup_thread_main, ca) == 0) {
                pthread_detach(th);
                cleanup_armed = 1;
            } else {
                sconn_release(nc);
                free(ca);
            }
        }
    }
    if (!cleanup_armed && notify != MACH_PORT_NULL) {
        mach_port_mod_refs(mach_task_self(), notify, MACH_PORT_RIGHT_SEND, -1);
        mach_port_mod_refs(mach_task_self(), notify, MACH_PORT_RIGHT_RECEIVE, -1);
    }
    (void)spawn_serve(p0, nc);
    uint32_t buf[16];
    memset(buf, 0, sizeof(buf));
    mach_msg_header_t *rh = (mach_msg_header_t *)buf;
    rh->msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0, 0, MACH_MSGH_BITS_COMPLEX);
    rh->msgh_size = 64;
    rh->msgh_remote_port = reply_port;
    rh->msgh_local_port = MACH_PORT_NULL;
    rh->msgh_id = 32100;
    uint32_t *rw = buf;
    rw[6] = 2;
    mach_msg_port_descriptor_t d0;
    memset(&d0, 0, sizeof(d0));
    d0.name = p0;
    d0.disposition = MACH_MSG_TYPE_MOVE_SEND;
    d0.type = MACH_MSG_PORT_DESCRIPTOR;
    memcpy((uint8_t *)buf + 0x1c, &d0, sizeof(d0));
    mach_msg_port_descriptor_t d1;
    memset(&d1, 0, sizeof(d1));
    d1.name = memp;
    d1.disposition = MACH_MSG_TYPE_MOVE_SEND;
    d1.type = MACH_MSG_PORT_DESCRIPTOR;
    memcpy((uint8_t *)buf + 0x28, &d1, sizeof(d1));
    rw[13] = 0;
    rw[14] = 1;
    rw[15] = nc->owner_id;
    (void)ca_send_mach_reply(rh, 64, "W4SKY");
    sconn_release(nc);
}

static void handle_32001(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x24u);
    if (err != 0) {
        reply_retcode(reply_port, 32001, err);
        return;
    }
    uint32_t cid = ((uint32_t *)h)[8];
    pthread_mutex_lock(&g_wlock);
    struct sconn *c = sconn_find_owner_locked(cid);
    uint32_t pid = 0, ver = 0;
    int found = (c != NULL);
    if (found) {
        pid = (uint32_t)c->pid;
        ver = c->pidversion;
    }
    pthread_mutex_unlock(&g_wlock);
    if (!found) {
        reply_retcode(reply_port, 32001, 1002);
        return;
    }
    uint32_t words[5] = {0u, 1u, 0u, pid, ver};
    send_simple(reply_port, 0, 32001, 0, words, 5, 44);
}

static void handle_30059(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 36u);
    if (err != 0) {
        reply_retcode(reply_port, 30059, err);
        return;
    }
    uint32_t wid;
    memcpy(&wid, (uint32_t *)h + 8, sizeof(wid));
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(wid);
    int32_t x = 0, y = 0, w = 0, ht = 0;
    int ret = SL_WIRE_ERR_FAILURE;
    if (s != NULL) {
        ret = 0;
        w = s->w;
        ht = s->h;
    }
    pthread_mutex_unlock(&g_wlock);
    if (ret == 0)
        reply_shape_bounds(reply_port, 30059, 0, x, y, w, ht);
    else
        reply_retcode(reply_port, 30059, ret);
}

static void handle_30012(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 40u);
    if (err != 0) {
        reply_retcode(reply_port, 30012, err);
        return;
    }
    uint32_t *w = (uint32_t *)h;
    uint32_t wid = w[8];
    int32_t level = (int32_t)w[9];
    int dirty = 0;
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(wid);
    if (swin_conn_has_rights(s, conn) && s->level != level) {
        uint32_t old_fwid = g_focused_wid;
        s->level = level;
        wm_recompute_focus_locked();
        if (s->onscreen && s->surface != NULL) {
            mark_win_dirty_locked(s);
            mark_focus_transition_locked(old_fwid, g_focused_wid);
            dirty = 1;
        }
    }
    int pub_focus = sls_focus_notify_needed_locked();
    pthread_mutex_unlock(&g_wlock);
    if (pub_focus)
        sls_focus_notify_publish();
    if (dirty)
        ca_damage_notify();
    reply_retcode(reply_port, 30012, 0);
}

static void handle_30013(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 36u);
    if (err != 0) {
        reply_retcode(reply_port, 30013, err);
        return;
    }
    uint32_t wid;
    memcpy(&wid, (uint32_t *)h + 8, sizeof(wid));
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(wid);
    int32_t level = s != NULL ? (int32_t)s->level : 0;
    pthread_mutex_unlock(&g_wlock);
    if (s != NULL)
        reply_value_body(reply_port, 30013, 0, (uint32_t)level);
    else
        reply_retcode(reply_port, 30013, SL_WIRE_ERR_FAILURE);
}

static void handle_30041(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 44u);
    if (err != 0) {
        reply_retcode(reply_port, 30041, err);
        return;
    }
    uint32_t *w = (uint32_t *)h;
    uint32_t wid = w[8];
    float alpha = 0.0f;
    memcpy(&alpha, &w[9], sizeof(alpha));
    int dirty = 0;
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(wid);
    if (swin_conn_has_rights(s, conn) && s->alpha != alpha) {
        if (s->onscreen && s->surface != NULL) {
            mark_win_dirty_locked(s);
            dirty = 1;
        }
        s->alpha = alpha;
    }
    pthread_mutex_unlock(&g_wlock);
    if (dirty)
        ca_damage_notify();
    reply_retcode(reply_port, 30041, 0);
}

static void handle_30042(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 36u);
    if (err != 0) {
        reply_retcode(reply_port, 30042, err);
        return;
    }
    uint32_t wid;
    memcpy(&wid, (uint32_t *)h + 8, sizeof(wid));
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(wid);
    float alpha = s != NULL ? s->alpha : 0.0f;
    pthread_mutex_unlock(&g_wlock);
    uint32_t bits = 0;
    memcpy(&bits, &alpha, sizeof(bits));
    reply_value_body(reply_port, 30042, 0, bits);
}

static void handle_30060(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 36u);
    if (err != 0) {
        reply_retcode(reply_port, 30060, err);
        return;
    }
    uint32_t wid;
    memcpy(&wid, (uint32_t *)h + 8, sizeof(wid));
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(wid);
    double x = 0.0, y = 0.0, w = 0.0, ht = 0.0;
    int found = s != NULL;
    if (found) {
        if (s->w == 0 && s->h == 0) {
            x = INFINITY;
            y = INFINITY;
        } else {
            x = (double)s->x;
            y = (double)s->y;
            w = (double)s->w;
            ht = (double)s->h;
        }
    }
    pthread_mutex_unlock(&g_wlock);
    if (found)
        reply_frame_bounds_body(reply_port, 30060, 0, x, y, w, ht);
    else
        reply_retcode(reply_port, 30060, SL_WIRE_ERR_FAILURE);
}

static void handle_30434(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 40u);
    if (err != 0) {
        reply_retcode(reply_port, 30434, err);
        return;
    }
    uint32_t *w = (uint32_t *)h;
    int16_t sub = sl_wire_sublevel_from_level((int32_t)w[9]);
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(w[8]);
    if (swin_conn_has_rights(s, conn))
        s->sublevel = sub;
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 30434, 0);
}

static void handle_30435(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 36u);
    if (err != 0) {
        reply_retcode(reply_port, 30435, err);
        return;
    }
    uint32_t wid;
    memcpy(&wid, (uint32_t *)h + 8, sizeof(wid));
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(wid);
    int32_t sub = s != NULL ? sl_wire_sublevel_reply((int16_t)s->sublevel) : 0;
    int found = s != NULL;
    pthread_mutex_unlock(&g_wlock);
    if (found)
        reply_value_body(reply_port, 30435, 0, (uint32_t)sub);
    else
        reply_retcode(reply_port, 30435, SL_WIRE_ERR_FAILURE);
}

static void handle_30005(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 36u);
    if (err != 0) {
        if (reply_port != MACH_PORT_NULL)
            reply_retcode(reply_port, 30005, err);
        return;
    }
    uint32_t wid;
    memcpy(&wid, (uint32_t *)h + 8, sizeof(wid));
    IOSurfaceRef old_surf = NULL;
    IOSurfaceRef old_prev = NULL;
    IOSurfaceRef anim_surf = NULL;
    int dirty = 0;
    uint32_t dismissed_grab_wid = 0u;
    pthread_mutex_lock(&g_wlock);
    sls_winlist_snapshot_t wl_before, wl_after;
    wm_winlist_snapshot_locked(&wl_before);
    struct swin *s = swin_find(wid);
    if (swin_conn_has_rights(s, conn)) {
        uint32_t old_fwid = g_focused_wid;
        if (s->onscreen && s->surface != NULL) {
            mark_win_dirty_locked(s);
            dirty = 1;
        }
        old_surf = s->surface;
        s->surface = NULL;
        old_prev = s->prev_surface;
        s->prev_surface = NULL;
        if (s->port != MACH_PORT_NULL)
            mach_port_mod_refs(mach_task_self(), s->port, MACH_PORT_RIGHT_RECEIVE, -1);
        s->port = MACH_PORT_NULL;
        s->used = 0;
        ssurf_clear_window_locked(wid);
        wm_clear_window_pointer_state_locked(wid);
        if (sls_modal_grab_on_window_hidden(&g_modal_grab, wid, &dismissed_grab_wid))
            g_modal_grab_conn = NULL;
        if (g_min_anim_active && g_min_anim_wid == wid) {
            int ax, ay, aw, ah;
            min_anim_rect_at(g_min_progress, &ax, &ay, &aw, &ah);
            ca_damage_mark_rect(ax - 4, ay - 4, ax + aw + 4, ay + ah + 4);
            g_min_anim_active = 0;
            g_min_anim_wid = 0;
            g_min_anim_reverse = 0;
            anim_surf = g_min_anim_surface;
            g_min_anim_surface = NULL;
            dirty = 1;
        }
        if (g_focused_wid == wid) {
            wm_recompute_focus_locked();
            mark_focus_transition_locked(old_fwid, g_focused_wid);
            if (old_fwid != g_focused_wid)
                dirty = 1;
        }
        if (g_key_wid == wid)
            g_key_wid = g_focused_wid;
    }
    wm_winlist_snapshot_locked(&wl_after);
    int pub_focus = sls_focus_notify_needed_locked();
    int pub_shield = sls_shield_notify_needed_locked();
    int pub_winlist = sls_winlist_snapshot_changed(&wl_before, &wl_after);
    pthread_mutex_unlock(&g_wlock);
    if (pub_focus)
        sls_focus_notify_publish();
    if (pub_shield)
        sls_shield_notify_publish();
    if (pub_winlist)
        sls_window_list_notify_publish();
    if (dismissed_grab_wid != 0u)
        sls_modal_grab_notify_dismissed(dismissed_grab_wid, CA_GRAB_DISMISS_WINDOW_CLOSED);
    if (old_surf != NULL)
        release_win_surface(old_surf);
    if (old_prev != NULL)
        release_win_surface(old_prev);
    if (anim_surf != NULL)
        release_win_surface(anim_surf);
    if (dirty)
        ca_damage_notify();
    if (reply_port != MACH_PORT_NULL)
        reply_retcode(reply_port, 30005, 0);
}

static void send_win_reply(mach_port_t reply_port, int32_t req_id, const ca_msg_win_rep_t *rep_in) {
    ca_msg_win_rep_t rep = *rep_in;
    rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
    rep.header.msgh_size = sizeof(rep);
    rep.header.msgh_remote_port = reply_port;
    rep.header.msgh_local_port = MACH_PORT_NULL;
    rep.header.msgh_reserved = 0;
    rep.header.msgh_id = req_id + 100;
    (void)ca_send_mach_reply(&rep.header, sizeof(rep), "W6SKY");
}

static void handle_win_set_surface(mach_port_t reply_port, mach_msg_header_t *h) {
    ca_msg_win_set_surface_req_t *req = (ca_msg_win_set_surface_req_t *)h;
    ca_msg_win_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    if (!(h->msgh_bits & MACH_MSGH_BITS_COMPLEX) || req->body.msgh_descriptor_count < 1) {
        rep.status = 1001;
        send_win_reply(reply_port, CA_MSG_WIN_SET_SURFACE, &rep);
        return;
    }

    IOSurfaceRef surf = NULL;
    if (req->surface_port.name != MACH_PORT_NULL) {
        mach_port_t pname = req->surface_port.name;
        surf = IOSurfaceLookupFromMachPort(pname);
        mach_port_deallocate(mach_task_self(), pname);
        req->surface_port.name = MACH_PORT_NULL;
        if (surf == NULL) {
            fprintf(stderr, "W6SKY set_surface wid=%u lookup port=%u failed\n", req->wid, pname);
            rep.status = 1000;
            send_win_reply(reply_port, CA_MSG_WIN_SET_SURFACE, &rep);
            return;
        }
    }

    IOSurfaceRef drop_evict_a = NULL;
    IOSurfaceRef drop_evict_b = NULL;
    IOSurfaceRef drop_dup = NULL;
    int dirty = 0;
    uint32_t dismissed_grab_wid = 0u;
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(req->wid);
    if (s == NULL) {
        pthread_mutex_unlock(&g_wlock);
        if (surf != NULL)
            release_win_surface(surf);
        rep.status = 1000;
        send_win_reply(reply_port, CA_MSG_WIN_SET_SURFACE, &rep);
        return;
    }
    if (surf == NULL && h->msgh_size >= sizeof(ca_msg_win_set_surface_req_t) &&
        (req->flags & CA_WIN_SET_SURFACE_FLAG_DROP_PREV) != 0u) {
        IOSurfaceRef drop_prev = s->prev_surface;
        s->prev_surface = NULL;
        if (s->surface != NULL) {
            rep.surface_id = (uint32_t)IOSurfaceGetID(s->surface);
            rep.width = (uint32_t)IOSurfaceGetWidth(s->surface);
            rep.height = (uint32_t)IOSurfaceGetHeight(s->surface);
        }
        pthread_mutex_unlock(&g_wlock);
        if (drop_prev != NULL)
            release_win_surface(drop_prev);
        rep.status = 0;
        send_win_reply(reply_port, CA_MSG_WIN_SET_SURFACE, &rep);
        return;
    }
    int64_t now_ns = sky_mono_ns();
    if (surf == NULL && (s->live_resizing || now_ns < s->resize_pin_until_ns) &&
        s->surface != NULL) {
        rep.surface_id = (uint32_t)IOSurfaceGetID(s->surface);
        rep.width = (uint32_t)IOSurfaceGetWidth(s->surface);
        rep.height = (uint32_t)IOSurfaceGetHeight(s->surface);
        pthread_mutex_unlock(&g_wlock);
        rep.status = 0;
        send_win_reply(reply_port, CA_MSG_WIN_SET_SURFACE, &rep);
        return;
    }
    uint32_t old_fwid = g_focused_wid;
    sls_winlist_snapshot_t wl_before, wl_after;
    wm_winlist_snapshot_locked(&wl_before);
    int old_titled = s->titled;
    int32_t old_y = s->y;
    sl_shadow_params_t old_sh;
    int old_has_shadow =
        s->onscreen ? resolve_win_shadow_locked(s, s->wid == g_focused_wid, &old_sh) : 0;
    IOSurfaceRef old_surf = s->surface;
    size_t old_w = (old_surf != NULL) ? IOSurfaceGetWidth(old_surf) : 0;
    size_t old_h = (old_surf != NULL) ? IOSurfaceGetHeight(old_surf) : 0;
    int same_size = (surf != NULL && old_surf != NULL && IOSurfaceGetWidth(surf) == old_w &&
                     IOSurfaceGetHeight(surf) == old_h);
    if (same_size && !s->live_resizing) {
        IOSurfaceID new_id = IOSurfaceGetID(surf);
        if (new_id != 0 && new_id == IOSurfaceGetID(old_surf)) {
            /* Same surface re-submitted: keep existing wrapper so use-count stays unified. */
            drop_dup = surf;
        } else if (s->prev_surface != NULL && new_id != 0 &&
                   IOSurfaceGetID(s->prev_surface) == new_id) {
            /* Double-buffer ping-pong hit: swap cached wrapper with zero unmap/remap churn. */
            IOSurfaceRef reuse = s->prev_surface;
            s->prev_surface = old_surf;
            s->prev_surface_ns = sky_mono_ns();
            s->surface = reuse;
            s->content_rev++;
            drop_dup = surf;
        } else {
            drop_evict_a = s->prev_surface;
            s->prev_surface = old_surf;
            s->prev_surface_ns = (old_surf != NULL) ? sky_mono_ns() : 0;
            s->surface = surf;
            s->content_rev++;
        }
    } else {
        drop_evict_a = old_surf;
        drop_evict_b = s->prev_surface;
        s->surface = surf;
        s->prev_surface = NULL;
        if (old_surf != surf)
            s->content_rev++;
    }
    IOSurfaceRef active_surf = s->surface;
    if (active_surf != NULL) {
        /* Keep the resize protection armed for the whole drag: late surfaces
         * arriving mid-drag must not let the remaining drag stretch. After
         * mouse-up, the first new-size surface ends the post-resize guard. */
        if (s->resize_blit_latched && !s->live_resizing) {
            int new_size = (old_surf == NULL) || !same_size;
            if (new_size)
                s->resize_blit_latched = 0;
        }
        s->resize_pin_until_ns = 0;
        rep.surface_id = (uint32_t)IOSurfaceGetID(active_surf);
        rep.width = (uint32_t)IOSurfaceGetWidth(active_surf);
        rep.height = (uint32_t)IOSurfaceGetHeight(active_surf);
        if (!s->titled && s->level == 0 && !s->menubar_extra && s->w >= 160 && s->h >= 100 &&
            s->conn != NULL && strcasestr(s->conn->app_name, "alacritty") != NULL) {
            s->titled = 1;
            if (s->title[0] == '\0')
                snprintf(s->title, CA_TITLE_MAX, "Alacritty");
        }
        s->y = sls_clamp_win_y(s->y, s->w, s->h, s->titled, s->menubar_extra, s->level);
        if (old_titled != s->titled || old_y != s->y)
            mark_win_dirty_params_locked(s, old_has_shadow ? &old_sh : NULL);
    }
    if (s->onscreen) {
        if (s->level >= CA_SHIELDING_WINDOW_LEVEL && active_surf != NULL)
            wm_on_shield_activated_locked(&dismissed_grab_wid);
        wm_recompute_focus_locked();
        if (old_surf != NULL && active_surf != NULL && old_titled == s->titled && old_y == s->y &&
            old_fwid == g_focused_wid) {
            if (same_size && !win_uses_content_alpha_shape_locked(s) &&
                h->msgh_size >= sizeof(ca_msg_win_set_surface_req_t) &&
                (req->flags & CA_WIN_SET_SURFACE_FLAG_DIRTY_RECT) != 0u && req->dirty_w > 0 &&
                req->dirty_h > 0) {
                int32_t dx0 = s->x + req->dirty_x;
                int32_t dy0 = s->y + req->dirty_y;
                int32_t dx1 = dx0 + req->dirty_w;
                int32_t dy1 = dy0 + req->dirty_h;
                if (dx0 < s->x)
                    dx0 = s->x;
                if (dy0 < s->y)
                    dy0 = s->y;
                if (dx1 > s->x + s->w)
                    dx1 = s->x + s->w;
                if (dy1 > s->y + s->h)
                    dy1 = s->y + s->h;
                if (dx1 > dx0 && dy1 > dy0)
                    ca_damage_mark_rect(dx0, dy0, dx1, dy1);
            } else {
                mark_win_content_or_shape_shadow_dirty_locked(s);
            }
        } else if (old_y != s->y) {
            mark_win_move_dirty_locked(s, s->x, old_y, s->w, s->h);
        } else {
            mark_win_dirty_locked(s);
        }
        mark_focus_transition_locked(old_fwid, g_focused_wid);
        dirty = 1;
    }
    wm_winlist_snapshot_locked(&wl_after);
    int pub_focus = sls_focus_notify_needed_locked();
    int pub_shield = sls_shield_notify_needed_locked();
    int pub_winlist = sls_winlist_snapshot_changed(&wl_before, &wl_after);
    pthread_mutex_unlock(&g_wlock);
    if (pub_focus)
        sls_focus_notify_publish();
    if (pub_shield)
        sls_shield_notify_publish();
    if (pub_winlist)
        sls_window_list_notify_publish();
    if (dismissed_grab_wid != 0u)
        sls_modal_grab_notify_dismissed(dismissed_grab_wid, CA_GRAB_DISMISS_SHIELD);

    if (drop_dup != NULL)
        CFRelease(drop_dup);
    if (drop_evict_a != NULL)
        release_win_surface(drop_evict_a);
    if (drop_evict_b != NULL)
        release_win_surface(drop_evict_b);
    if (dirty) {
        ca_damage_notify();
    }
    ca_render_server_get_fast_present_info(&rep.present_seq, &rep.frame_crc, NULL, NULL);
    rep.status = 0;
    send_win_reply(reply_port, CA_MSG_WIN_SET_SURFACE, &rep);
}

static void handle_win_set_attrs(mach_port_t reply_port, mach_msg_header_t *h) {
    ca_msg_win_set_attrs_req_t *req = (ca_msg_win_set_attrs_req_t *)h;
    ca_msg_win_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    int dirty = 0;
    int pub_winlist = 0;
    uint32_t dismissed_grab_wid = 0u;
    pthread_mutex_lock(&g_wlock);
    sls_winlist_snapshot_t wl_before, wl_after;
    wm_winlist_snapshot_locked(&wl_before);
    struct swin *s = swin_find(req->wid);
    if (s != NULL) {
        int changed = 0;
        int level_changed = 0;
        if ((req->mask & CA_WIN_ATTR_ALPHA) && s->alpha != req->alpha) {
            s->alpha = req->alpha;
            changed = 1;
        }
        if (req->mask & CA_WIN_ATTR_LEVEL) {
            /* Keep the real window level (normal 0, floating 3, modal 8, negative,
             * menu/status/popup >= 20).  AppKit sends real levels now; never
             * canonicalize one level into another here. */
            if (s->level != req->level) {
                s->level = req->level;
                changed = 1;
                level_changed = 1;
            }
        }
        if (req->mask & CA_WIN_ATTR_MENUBAR_EXTRA) {
            int me = req->opaque ? 1 : 0;
            if (s->menubar_extra != me) {
                s->menubar_extra = me;
                changed = 1;
                level_changed = 1;
            }
        }
        if (req->mask & CA_WIN_ATTR_OPAQUE) {
            int op = req->opaque ? 1 : 0;
            if (s->opaque != op) {
                /* The shadow may disappear or change style: damage the old bounds too. */
                if (s->onscreen && s->surface != NULL)
                    mark_win_dirty_locked(s);
                s->opaque = op;
                changed = 1;
            }
        }
        if (req->mask & CA_WIN_ATTR_IGNORES_MOUSE_EVENTS) {
            /* Click-through state affects input routing only, not visual output
             * or the observable window-list snapshot. */
            s->ignores_mouse_events = req->ignores_mouse_events ? 1 : 0;
        }
        int32_t clamped_y =
            sls_clamp_win_y(s->y, s->w, s->h, s->titled, s->menubar_extra, s->level);
        if (clamped_y != s->y) {
            if (s->onscreen && s->surface != NULL)
                mark_win_dirty_locked(s);
            s->y = clamped_y;
            changed = 1;
        }
        if (changed && s->onscreen && s->surface != NULL) {
            uint32_t old_fwid = g_focused_wid;
            if (s->level >= CA_SHIELDING_WINDOW_LEVEL)
                wm_on_shield_activated_locked(&dismissed_grab_wid);
            if (level_changed)
                wm_recompute_focus_locked();
            mark_win_dirty_locked(s);
            mark_focus_transition_locked(old_fwid, g_focused_wid);
            dirty = 1;
        }
        rep.status = 0;
    } else {
        rep.status = 1000;
    }
    wm_winlist_snapshot_locked(&wl_after);
    pub_winlist = sls_winlist_snapshot_changed(&wl_before, &wl_after);
    int pub_focus = sls_focus_notify_needed_locked();
    int pub_shield = sls_shield_notify_needed_locked();
    pthread_mutex_unlock(&g_wlock);
    if (pub_focus)
        sls_focus_notify_publish();
    if (pub_shield)
        sls_shield_notify_publish();
    if (pub_winlist)
        sls_window_list_notify_publish();
    if (dismissed_grab_wid != 0u)
        sls_modal_grab_notify_dismissed(dismissed_grab_wid, CA_GRAB_DISMISS_SHIELD);

    if (dirty) {
        ca_damage_notify();
    }
    ca_render_server_get_fast_present_info(&rep.present_seq, &rep.frame_crc, NULL, NULL);
    send_win_reply(reply_port, CA_MSG_WIN_SET_ATTRS, &rep);
}

static void sls_load_harmony_prefs_startup(void) {
    CFStringRef domain = CFSTR("org.edenos.Harmony");
    char req_theme_id[SL_HARMONY_THEME_ID_MAX] = "modern";
    uint32_t accent = SL_HARMONY_ACCENT_TEAL;
    uint32_t blur = 0; /* Default OFF: 0 blur cache bytes */
    uint32_t reduce_motion = 0;
    uint32_t high_contrast = 0;

    CFPropertyListRef v = CFPreferencesCopyAppValue(CFSTR("ThemeId"), domain);
    if (v != NULL) {
        if (CFGetTypeID(v) == CFStringGetTypeID()) {
            char buf[SL_HARMONY_THEME_ID_MAX] = {0};
            if (CFStringGetCString((CFStringRef)v, buf, (CFIndex)sizeof(buf),
                                   kCFStringEncodingUTF8) &&
                buf[0] != '\0') {
                snprintf(req_theme_id, sizeof(req_theme_id), "%s", buf);
            }
        }
        CFRelease(v);
    } else {
        v = CFPreferencesCopyAppValue(CFSTR("ThemeFamily"), domain);
        if (v != NULL) {
            if (CFGetTypeID(v) == CFStringGetTypeID()) {
                char buf[SL_HARMONY_THEME_ID_MAX] = {0};
                if (CFStringGetCString((CFStringRef)v, buf, (CFIndex)sizeof(buf),
                                       kCFStringEncodingUTF8) &&
                    buf[0] != '\0') {
                    snprintf(req_theme_id, sizeof(req_theme_id), "%s", buf);
                }
            }
            CFRelease(v);
        }
    }

    char resolved_id[SL_HARMONY_THEME_ID_MAX] = "modern";
    (void)CUIHarmonyThemeResolveId(req_theme_id, resolved_id, sizeof(resolved_id));
    uint32_t theme = (uint32_t)CUIHarmonyThemeLegacyFamilyFromId(resolved_id);
    /* Single owner for default blur: active theme's compiled defaultBackdropBlur. */
    blur = CUIHarmonyThemeDefaultBackdropBlurForId(resolved_id) ? 1u : 0u;

    v = CFPreferencesCopyAppValue(CFSTR("AccentColor"), domain);
    if (v != NULL) {
        if (CFGetTypeID(v) == CFStringGetTypeID()) {
            CFStringRef s = (CFStringRef)v;
            if (CFStringCompare(s, CFSTR("Sage"), kCFCompareCaseInsensitive) == kCFCompareEqualTo)
                accent = SL_HARMONY_ACCENT_SAGE;
            else if (CFStringCompare(s, CFSTR("Amber"), kCFCompareCaseInsensitive) ==
                     kCFCompareEqualTo)
                accent = SL_HARMONY_ACCENT_AMBER;
            else if (CFStringCompare(s, CFSTR("Terracotta"), kCFCompareCaseInsensitive) ==
                     kCFCompareEqualTo)
                accent = SL_HARMONY_ACCENT_TERRACOTTA;
            else if (CFStringCompare(s, CFSTR("Indigo"), kCFCompareCaseInsensitive) ==
                     kCFCompareEqualTo)
                accent = SL_HARMONY_ACCENT_INDIGO;
            else if (CFStringCompare(s, CFSTR("Graphite"), kCFCompareCaseInsensitive) ==
                     kCFCompareEqualTo)
                accent = SL_HARMONY_ACCENT_GRAPHITE;
            else
                accent = SL_HARMONY_ACCENT_TEAL;
        }
        CFRelease(v);
    }

    v = CFPreferencesCopyAppValue(CFSTR("GlassStyle"), domain);
    if (v != NULL) {
        if (CFGetTypeID(v) == CFNumberGetTypeID()) {
            int32_t lvl = 0;
            if (CFNumberGetValue((CFNumberRef)v, kCFNumberSInt32Type, &lvl)) {
                blur = (lvl <= 0) ? 0u : ((lvl >= 2) ? 2u : 1u);
            }
        }
        CFRelease(v);
    } else {
        v = CFPreferencesCopyAppValue(CFSTR("EnableBackdropBlur"), domain);
        if (v != NULL) {
            if (CFGetTypeID(v) == CFBooleanGetTypeID())
                blur = CFBooleanGetValue((CFBooleanRef)v) ? 1u : 0u;
            CFRelease(v);
        }
    }
    /* Optional env override for debugging/testing */
    const char *env_blur = getenv("EDEN_BACKDROP_BLUR");
    if (env_blur != NULL) {
        if (strcmp(env_blur, "2") == 0)
            blur = 2u;
        else if (strcmp(env_blur, "1") == 0 || strcmp(env_blur, "true") == 0)
            blur = 1u;
        else if (strcmp(env_blur, "0") == 0 || strcmp(env_blur, "false") == 0)
            blur = 0u;
    }

    v = CFPreferencesCopyAppValue(CFSTR("ReduceMotion"), domain);
    if (v != NULL) {
        if (CFGetTypeID(v) == CFBooleanGetTypeID())
            reduce_motion = CFBooleanGetValue((CFBooleanRef)v) ? 1u : 0u;
        CFRelease(v);
    }

    v = CFPreferencesCopyAppValue(CFSTR("IncreaseContrast"), domain);
    if (v != NULL) {
        if (CFGetTypeID(v) == CFBooleanGetTypeID())
            high_contrast = CFBooleanGetValue((CFBooleanRef)v) ? 1u : 0u;
        CFRelease(v);
    }

    pthread_mutex_lock(&g_wlock);
    g_harmony_theme_family = theme;
    snprintf(g_harmony_theme_id, sizeof(g_harmony_theme_id), "%s", resolved_id);
    g_harmony_accent_color = accent;
    g_harmony_backdrop_blur = blur;
    g_harmony_reduce_motion = reduce_motion;
    g_harmony_increase_contrast = high_contrast;
    pthread_mutex_unlock(&g_wlock);

    ca_render_server_sync_blur_policy((int)blur, resolved_id, high_contrast);
}

static void sls_persist_harmony_prefs(const char *theme_id, uint32_t theme, uint32_t accent,
                                      uint32_t blur, uint32_t reduce_motion,
                                      uint32_t high_contrast) {
    CFStringRef domain = CFSTR("org.edenos.Harmony");
    CFStringRef theme_id_str = CFStringCreateWithCString(
        kCFAllocatorDefault, (theme_id && theme_id[0]) ? theme_id : "modern",
        kCFStringEncodingUTF8);
    CFStringRef theme_str =
        (theme == SL_HARMONY_THEME_CLASSIC) ? CFSTR("Classic") : CFSTR("Modern");
    CFStringRef accent_str = CFSTR("Teal");
    switch (accent) {
    case SL_HARMONY_ACCENT_SAGE:
        accent_str = CFSTR("Sage");
        break;
    case SL_HARMONY_ACCENT_AMBER:
        accent_str = CFSTR("Amber");
        break;
    case SL_HARMONY_ACCENT_TERRACOTTA:
        accent_str = CFSTR("Terracotta");
        break;
    case SL_HARMONY_ACCENT_INDIGO:
        accent_str = CFSTR("Indigo");
        break;
    case SL_HARMONY_ACCENT_GRAPHITE:
        accent_str = CFSTR("Graphite");
        break;
    case SL_HARMONY_ACCENT_TEAL:
    default:
        accent_str = CFSTR("Teal");
        break;
    }
    int32_t glass_lvl = (blur > 2u) ? 2 : (int32_t)blur;
    CFNumberRef glass_num = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &glass_lvl);
    CFMutableDictionaryRef batch = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 8, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (batch != NULL) {
        if (theme_id_str != NULL)
            CFDictionarySetValue(batch, CFSTR("ThemeId"), theme_id_str);
        CFDictionarySetValue(batch, CFSTR("ThemeFamily"), theme_str);
        CFDictionarySetValue(batch, CFSTR("AccentColor"), accent_str);
        CFDictionarySetValue(batch, CFSTR("EnableBackdropBlur"),
                             (blur > 0u) ? kCFBooleanTrue : kCFBooleanFalse);
        if (glass_num != NULL)
            CFDictionarySetValue(batch, CFSTR("GlassStyle"), glass_num);
        CFDictionarySetValue(batch, CFSTR("ReduceMotion"),
                             reduce_motion ? kCFBooleanTrue : kCFBooleanFalse);
        CFDictionarySetValue(batch, CFSTR("IncreaseContrast"),
                             high_contrast ? kCFBooleanTrue : kCFBooleanFalse);
        CFPreferencesSetMultiple(batch, NULL, domain, kCFPreferencesCurrentUser,
                                 kCFPreferencesAnyHost);
        CFRelease(batch);
    }
    if (theme_id_str != NULL)
        CFRelease(theme_id_str);
    if (glass_num != NULL)
        CFRelease(glass_num);
    (void)CFPreferencesAppSynchronize(domain);
}

typedef struct sls_persist_prefs_args {
    char theme_id[SL_HARMONY_THEME_ID_MAX];
    uint32_t theme;
    uint32_t accent;
    uint32_t blur;
    uint32_t reduce_motion;
    uint32_t high_contrast;
} sls_persist_prefs_args_t;

static void *sls_persist_harmony_prefs_thread(void *arg) {
    sls_persist_prefs_args_t *p = (sls_persist_prefs_args_t *)arg;
    if (p != NULL) {
        sls_persist_harmony_prefs(p->theme_id, p->theme, p->accent, p->blur, p->reduce_motion,
                                  p->high_contrast);
        free(p);
    }
    return NULL;
}

static void sls_persist_harmony_prefs_async(const char *theme_id, uint32_t theme, uint32_t accent,
                                            uint32_t blur, uint32_t reduce_motion,
                                            uint32_t high_contrast) {
    sls_persist_prefs_args_t *p = (sls_persist_prefs_args_t *)calloc(1, sizeof(*p));
    if (p == NULL) {
        sls_persist_harmony_prefs(theme_id, theme, accent, blur, reduce_motion, high_contrast);
        return;
    }
    snprintf(p->theme_id, sizeof(p->theme_id), "%s",
             (theme_id && theme_id[0]) ? theme_id : "modern");
    p->theme = theme;
    p->accent = accent;
    p->blur = blur;
    p->reduce_motion = reduce_motion;
    p->high_contrast = high_contrast;
    pthread_t th;
    if (pthread_create(&th, NULL, sls_persist_harmony_prefs_thread, p) == 0) {
        pthread_detach(th);
    } else {
        sls_persist_harmony_prefs(p->theme_id, p->theme, p->accent, p->blur, p->reduce_motion,
                                  p->high_contrast);
        free(p);
    }
}

static void handle_set_harmony_prefs(mach_port_t reply_port, mach_msg_header_t *h) {
    ca_msg_harmony_prefs_req_t *req = (ca_msg_harmony_prefs_req_t *)h;
    ca_msg_harmony_prefs_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    uint32_t mask = req->mask ? req->mask : SL_HARMONY_PREF_ALL;
    uint32_t theme, accent, blur, reduce_motion, high_contrast, seq;
    int visual_changed = 0, family_changed = 0, blur_changed = 0;
    uint32_t disp_w = 0, disp_h = 0;
    ca_render_server_get_display_size(&disp_w, &disp_h);

    pthread_mutex_lock(&g_wlock);
    int32_t old_menubar_h =
        ca_render_server_get_menubar_height() + ca_render_server_get_menubar_shadow_height();
    char old_theme_id[SL_HARMONY_THEME_ID_MAX];
    snprintf(old_theme_id, sizeof(old_theme_id), "%s", g_harmony_theme_id);
    uint32_t old_accent = g_harmony_accent_color;
    uint32_t old_blur = g_harmony_backdrop_blur;
    uint32_t old_high_contrast = g_harmony_increase_contrast;
    if ((mask & SL_HARMONY_PREF_THEME_ID) && req->theme_id[0] != '\0') {
        char req_copy[SL_HARMONY_THEME_ID_MAX];
        memcpy(req_copy, req->theme_id, sizeof(req_copy));
        req_copy[sizeof(req_copy) - 1] = '\0';
        char resolved_id[SL_HARMONY_THEME_ID_MAX] = "modern";
        (void)CUIHarmonyThemeResolveId(req_copy, resolved_id, sizeof(resolved_id));
        snprintf(g_harmony_theme_id, sizeof(g_harmony_theme_id), "%s", resolved_id);
        g_harmony_theme_family = (uint32_t)CUIHarmonyThemeLegacyFamilyFromId(resolved_id);
    } else if (mask & SL_HARMONY_PREF_THEME_FAMILY) {
        const char *fid = CUIHarmonyThemeIdFromLegacyFamily(
            (req->theme_family == SL_HARMONY_THEME_CLASSIC) ? CUIHarmonyThemeFamilyClassic
                                                            : CUIHarmonyThemeFamilyModern);
        char resolved_id[SL_HARMONY_THEME_ID_MAX] = "modern";
        (void)CUIHarmonyThemeResolveId(fid, resolved_id, sizeof(resolved_id));
        snprintf(g_harmony_theme_id, sizeof(g_harmony_theme_id), "%s", resolved_id);
        g_harmony_theme_family = (uint32_t)CUIHarmonyThemeLegacyFamilyFromId(resolved_id);
    }
    if (mask & SL_HARMONY_PREF_ACCENT_COLOR) {
        g_harmony_accent_color = (req->accent_color <= SL_HARMONY_ACCENT_GRAPHITE)
                                     ? req->accent_color
                                     : SL_HARMONY_ACCENT_TEAL;
    }
    if (mask & SL_HARMONY_PREF_BACKDROP_BLUR) {
        g_harmony_backdrop_blur = (req->backdrop_blur > 2u) ? 2u : req->backdrop_blur;
    }
    if (mask & SL_HARMONY_PREF_REDUCE_MOTION) {
        g_harmony_reduce_motion = req->reduce_motion ? 1u : 0u;
    }
    if (mask & SL_HARMONY_PREF_INCREASE_CONTRAST) {
        g_harmony_increase_contrast = req->increase_contrast ? 1u : 0u;
    }
    g_harmony_prefs_seq++;

    char theme_id[SL_HARMONY_THEME_ID_MAX];
    snprintf(theme_id, sizeof(theme_id), "%s", g_harmony_theme_id);
    theme = g_harmony_theme_family;
    accent = g_harmony_accent_color;
    blur = g_harmony_backdrop_blur;
    reduce_motion = g_harmony_reduce_motion;
    high_contrast = g_harmony_increase_contrast;
    seq = g_harmony_prefs_seq;
    family_changed = (strcmp(theme_id, old_theme_id) != 0);
    visual_changed = (family_changed || accent != old_accent || blur != old_blur ||
                      high_contrast != old_high_contrast);
    blur_changed = (blur != old_blur);
    (void)blur_changed;
    pthread_mutex_unlock(&g_wlock);

    ca_render_server_sync_blur_policy((int)blur, theme_id, high_contrast);

    if (visual_changed) {
        pthread_mutex_lock(&g_wlock);
        int32_t new_menubar_h =
            ca_render_server_get_menubar_height() + ca_render_server_get_menubar_shadow_height();
        int32_t repaint_h = new_menubar_h > old_menubar_h ? new_menubar_h : old_menubar_h;
        if (disp_w > 0)
            ca_damage_mark_rect(0, 0, (int32_t)disp_w, repaint_h);
        for (int i = 0; i < MAX_WIN; i++) {
            struct swin *w = &g_wins[i];
            if (!w->used || !w->onscreen || w->menubar_extra)
                continue;
            int has_backdrop = (w->backdrop_material > SL_BACKDROP_MATERIAL_NONE &&
                                w->backdrop_material <= SL_BACKDROP_MATERIAL_MAX);
            if (w->surface == NULL && !has_backdrop)
                continue;
            if (w->titled || has_backdrop)
                mark_win_frame_dirty_locked(w);
            if (family_changed)
                mark_win_shadow_corners_dirty_locked(w);
        }
        if (g_switcher.active)
            wm_mark_switcher_dirty_locked();
        pthread_mutex_unlock(&g_wlock);
        /* Wake the compositor immediately before replying or persisting prefs
         * so Glass/theme changes appear on the very next frame. */
        ca_damage_notify();
    }

    rep.status = 0;
    rep.theme_family = theme;
    snprintf(rep.theme_id, sizeof(rep.theme_id), "%s", theme_id);
    rep.accent_color = accent;
    rep.backdrop_blur = blur;
    rep.reduce_motion = reduce_motion;
    rep.increase_contrast = high_contrast;
    rep.blur_cache_bytes = (uint64_t)ca_render_server_get_blur_cache_bytes();
    rep.blur_cache_cap_bytes = (uint64_t)sl_backdrop_cache_max_bytes();
    rep.prefs_seq = seq;

    rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
    rep.header.msgh_size = sizeof(rep);
    rep.header.msgh_remote_port = reply_port;
    rep.header.msgh_local_port = MACH_PORT_NULL;
    rep.header.msgh_id = CA_MSG_SET_HARMONY_PREFS + 100;
    (void)ca_send_mach_reply(&rep.header, sizeof(rep), "W6SKY");

    sls_persist_harmony_prefs_async(theme_id, theme, accent, blur, reduce_motion, high_contrast);
}

static void handle_get_harmony_prefs(mach_port_t reply_port, mach_msg_header_t *h) {
    (void)h;
    ca_msg_harmony_prefs_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    pthread_mutex_lock(&g_wlock);
    rep.theme_family = g_harmony_theme_family;
    snprintf(rep.theme_id, sizeof(rep.theme_id), "%s", g_harmony_theme_id);
    rep.accent_color = g_harmony_accent_color;
    rep.backdrop_blur = g_harmony_backdrop_blur;
    rep.reduce_motion = g_harmony_reduce_motion;
    rep.increase_contrast = g_harmony_increase_contrast;
    rep.prefs_seq = g_harmony_prefs_seq;
    pthread_mutex_unlock(&g_wlock);

    rep.status = 0;
    rep.blur_cache_bytes = (uint64_t)ca_render_server_get_blur_cache_bytes();
    rep.blur_cache_cap_bytes = (uint64_t)sl_backdrop_cache_max_bytes();

    rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
    rep.header.msgh_size = sizeof(rep);
    rep.header.msgh_remote_port = reply_port;
    rep.header.msgh_local_port = MACH_PORT_NULL;
    rep.header.msgh_id = CA_MSG_GET_HARMONY_PREFS + 100;
    (void)ca_send_mach_reply(&rep.header, sizeof(rep), "W6SKY");
}

static void handle_win_set_backdrop(mach_port_t reply_port, mach_msg_header_t *h) {
    ca_msg_win_set_backdrop_req_t *req = (ca_msg_win_set_backdrop_req_t *)h;
    ca_msg_win_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    int dirty = 0;

    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(req->wid);
    if (s != NULL) {
        /* AppKit re-publishes these properties on every appearance change.
         * Only touch damage when a value actually changes so a no-op update
         * does not invalidate the full window + shadow bounds (#149). */
        int changed =
            (s->backdrop_material != req->material || s->backdrop_appearance != req->appearance ||
             s->backdrop_blur_radius != req->blur_radius ||
             s->backdrop_corner_radius != req->corner_radius ||
             s->backdrop_tint_opacity != req->tint_opacity);
        if (changed) {
            int material_changed = (s->backdrop_material != req->material ||
                                    s->backdrop_appearance != req->appearance ||
                                    s->backdrop_blur_radius != req->blur_radius ||
                                    s->backdrop_tint_opacity != req->tint_opacity);
            int corner_changed = (s->backdrop_corner_radius != req->corner_radius);
            s->backdrop_material = req->material;
            s->backdrop_appearance = req->appearance;
            s->backdrop_blur_radius = req->blur_radius;
            s->backdrop_corner_radius = req->corner_radius;
            s->backdrop_tint_opacity = req->tint_opacity;
            if (req->material > SL_BACKDROP_MATERIAL_NONE)
                s->opaque = 0;
            if (material_changed) {
                mark_win_dirty_locked(s);
                if (corner_changed)
                    mark_win_shadow_corners_dirty_locked(s);
            } else if (corner_changed) {
                mark_win_shadow_corners_dirty_locked(s);
            }
            if (s->onscreen && s->surface != NULL)
                dirty = 1;
        }
        rep.status = 0;
    } else {
        rep.status = 1000;
    }
    pthread_mutex_unlock(&g_wlock);

    if (dirty) {
        ca_damage_notify();
    }
    ca_render_server_get_fast_present_info(&rep.present_seq, &rep.frame_crc, NULL, NULL);
    send_win_reply(reply_port, CA_MSG_WIN_SET_BACKDROP, &rep);
}

static void handle_win_get_backdrop(mach_port_t reply_port, mach_msg_header_t *h) {
    ca_msg_win_get_backdrop_req_t *req = (ca_msg_win_get_backdrop_req_t *)h;
    ca_msg_win_get_backdrop_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(req->wid);
    if (s != NULL) {
        rep.status = 0;
        rep.material = s->backdrop_material;
        rep.appearance = s->backdrop_appearance;
        rep.blur_radius = s->backdrop_blur_radius;
        rep.corner_radius = s->backdrop_corner_radius;
        rep.tint_opacity = s->backdrop_tint_opacity;
    } else {
        rep.status = 1000;
    }
    pthread_mutex_unlock(&g_wlock);

    rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
    rep.header.msgh_size = sizeof(rep);
    rep.header.msgh_remote_port = reply_port;
    rep.header.msgh_local_port = MACH_PORT_NULL;
    rep.header.msgh_id = CA_MSG_WIN_GET_BACKDROP + 100;
    (void)ca_send_mach_reply(&rep.header, sizeof(rep), "W6SKY");
}

static void handle_win_set_shadow_rim(mach_port_t reply_port, mach_msg_header_t *h) {
    ca_msg_win_set_shadow_rim_req_t *req = (ca_msg_win_set_shadow_rim_req_t *)h;
    ca_msg_win_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    int dirty = 0;

    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(req->wid);
    if (s != NULL) {
        mark_win_dirty_locked(s);
        s->shadow_custom = 1;
        s->shadow_std_dev = req->std_dev;
        s->shadow_density = req->density;
        s->shadow_offset_x = req->offset_x;
        s->shadow_offset_y = req->offset_y;
        s->shadow_flags = req->flags;
        mark_win_dirty_locked(s);
        if (s->onscreen && s->surface != NULL)
            dirty = 1;
        rep.status = 0;
    } else {
        rep.status = 1000;
    }
    pthread_mutex_unlock(&g_wlock);

    if (dirty) {
        ca_damage_notify();
    }
    ca_render_server_get_fast_present_info(&rep.present_seq, &rep.frame_crc, NULL, NULL);
    send_win_reply(reply_port, CA_MSG_WIN_SET_SHADOW_RIM, &rep);
}

static void handle_win_get_shadow_rim(mach_port_t reply_port, mach_msg_header_t *h) {
    ca_msg_win_get_shadow_rim_req_t *req = (ca_msg_win_get_shadow_rim_req_t *)h;
    ca_msg_win_get_shadow_rim_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(req->wid);
    if (s != NULL) {
        rep.status = 0;
        rep.std_dev = s->shadow_std_dev;
        rep.density = s->shadow_density;
        rep.offset_x = s->shadow_offset_x;
        rep.offset_y = s->shadow_offset_y;
        rep.flags = s->shadow_flags;
    } else {
        rep.status = 1000;
    }
    pthread_mutex_unlock(&g_wlock);

    rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
    rep.header.msgh_size = sizeof(rep);
    rep.header.msgh_remote_port = reply_port;
    rep.header.msgh_local_port = MACH_PORT_NULL;
    rep.header.msgh_id = CA_MSG_WIN_GET_SHADOW_RIM + 100;
    (void)ca_send_mach_reply(&rep.header, sizeof(rep), "W6SKY");
}

static void handle_win_flush(mach_port_t reply_port, mach_msg_header_t *h) {
    ca_msg_win_flush_req_t *req = (ca_msg_win_flush_req_t *)h;
    ca_msg_win_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    int found = 0;
    int dirty = 0;
    int is_shield_or_login = 0;
    pthread_mutex_lock(&g_wlock);
    if (req->wid == 0) {
        found = 1;
        ca_damage_mark_full();
        dirty = 1;
    } else {
        struct swin *s = swin_find(req->wid);
        if (s != NULL) {
            found = 1;
            is_shield_or_login = (s->level >= 1000);
            if (s->onscreen && s->surface != NULL) {
                s->content_rev++;
                if (win_uses_content_alpha_shape_locked(s)) {
                    mark_win_shadow_dirty_locked(s);
                    dirty = 1;
                } else if (req->dirty_w > 0 && req->dirty_h > 0) {
                    int32_t dx0 = s->x + req->dirty_x;
                    int32_t dy0 = s->y + req->dirty_y;
                    int32_t dx1 = dx0 + req->dirty_w;
                    int32_t dy1 = dy0 + req->dirty_h;
                    if (dx0 < s->x)
                        dx0 = s->x;
                    if (dy0 < s->y)
                        dy0 = s->y;
                    if (dx1 > s->x + s->w)
                        dx1 = s->x + s->w;
                    if (dy1 > s->y + s->h)
                        dy1 = s->y + s->h;
                    if (dx1 > dx0 && dy1 > dy0) {
                        ca_damage_mark_rect(dx0, dy0, dx1, dy1);
                        dirty = 1;
                    }
                } else {
                    mark_win_content_dirty_locked(s);
                    dirty = 1;
                }
            }
        }
    }
    pthread_mutex_unlock(&g_wlock);

    if (!found) {
        rep.status = 1000;
        send_win_reply(reply_port, CA_MSG_WIN_FLUSH, &rep);
        return;
    }

    if (req->wid == 0 || is_shield_or_login) {
        /* Explicit full-screen sync flush or Login/Lock shielding window
         * flush (P2-LIVE-21): guarantee the shield is presented to the
         * framebuffer before returning to loginwindow. */
        ca_render_server_composite_dirty(&rep.present_seq, &rep.frame_crc, &rep.width, &rep.height);
    } else {
        /* P1-LIVE-33: Never block Mach IPC serve_thread on g_ca_lock during per-window
         * flushes; coalesce damage into the dedicated 60Hz kqueue compositor loop and
         * return immediately with the latest non-blocking present snapshot. */
        if (dirty || ca_damage_has_pending())
            ca_damage_notify();
        ca_render_server_get_fast_present_info(&rep.present_seq, &rep.frame_crc, &rep.width,
                                               &rep.height);
    }
    rep.status = 0;
    send_win_reply(reply_port, CA_MSG_WIN_FLUSH, &rep);
}

static void handle_win_set_title(mach_port_t reply_port, mach_msg_header_t *h) {
    ca_msg_win_set_title_req_t *req = (ca_msg_win_set_title_req_t *)h;
    ca_msg_win_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    int dirty = 0;
    int pub_winlist = 0;
    int pub_menubar = 0;

    pthread_mutex_lock(&g_wlock);
    sls_winlist_snapshot_t wl_before, wl_after;
    wm_winlist_snapshot_locked(&wl_before);
    struct swin *s = swin_find(req->wid);
    if (s == NULL) {
        rep.status = 1000;
    } else {
        int new_titled = req->titled ? 1 : 0;
        char new_title[CA_TITLE_MAX];
        memcpy(new_title, req->title, CA_TITLE_MAX);
        new_title[CA_TITLE_MAX - 1] = '\0';
        if (!new_titled && s->level == 0 && !s->menubar_extra && s->w >= 160 && s->h >= 100 &&
            s->conn != NULL && strcasestr(s->conn->app_name, "alacritty") != NULL) {
            new_titled = 1;
            if (new_title[0] == '\0')
                snprintf(new_title, CA_TITLE_MAX, "Alacritty");
        }
        int changed = (s->titled != new_titled) || (strcmp(s->title, new_title) != 0);
        if (changed && s->onscreen && s->surface != NULL) {
            mark_win_dirty_locked(s);
            dirty = 1;
        }
        s->titled = new_titled;
        memcpy(s->title, new_title, CA_TITLE_MAX);
        int32_t clamped_y =
            sls_clamp_win_y(s->y, s->w, s->h, s->titled, s->menubar_extra, s->level);
        if (clamped_y != s->y) {
            if (!dirty && s->onscreen && s->surface != NULL) {
                mark_win_dirty_locked(s);
                dirty = 1;
            }
            s->y = clamped_y;
        }
        if (changed) {
            if (s->wid == g_focused_wid)
                pub_menubar = 1;
            fprintf(stderr, "W7SKY set_title wid=%u titled=%d title=%s\n", s->wid, s->titled,
                    s->title);
        }
        rep.status = 0;
        rep.width = (uint32_t)s->w;
        rep.height = (uint32_t)s->h;
        if (dirty) {
            mark_win_dirty_locked(s);
            if (s->wid == g_focused_wid) {
                uint32_t dw = 0, dh = 0;
                ca_render_server_get_display_size(&dw, &dh);
                int32_t mb_h = ca_render_server_get_menubar_height();
                int32_t band_w = (mb_h > 32) ? 960 : 480;
                if (dw > 0 && (int32_t)dw < band_w)
                    band_w = (int32_t)dw;
                ca_damage_mark_rect(0, 0, band_w, mb_h);
            }
        }
    }
    wm_winlist_snapshot_locked(&wl_after);
    pub_winlist = sls_winlist_snapshot_changed(&wl_before, &wl_after);
    pthread_mutex_unlock(&g_wlock);
    if (pub_winlist)
        sls_window_list_notify_publish();
    if (pub_menubar)
        sls_menubar_state_notify_publish();

    if (dirty)
        ca_damage_notify();
    ca_render_server_get_fast_present_info(&rep.present_seq, &rep.frame_crc, NULL, NULL);
    send_win_reply(reply_port, CA_MSG_WIN_SET_TITLE, &rep);
}

static int g_event_seq;

/* Overall pointer visibility is the union of every live connection's hide
 * count: one client hiding the pointer must not clear another client's hides,
 * and the pointer returns automatically when a hiding client exits or is
 * killed (its connection cleanup drops its count). */
static struct sconn *sconn_find_cid_locked(uint32_t cid) {
    for (struct sconn *c = g_conns; c != NULL; c = c->next)
        if (!c->dead && c->owner_id == cid)
            return c;
    return NULL;
}

static int cursor_visibility_recompute_locked(void) {
    int visible = (g_cursor_hide_count <= 0 && !g_cursor_obscured);
    int changed = (g_cursor_visible != visible);
    g_cursor_visible = visible;
    return changed;
}

static void cursor_visibility_apply(int changed) {
    if (!changed)
        return;
    int hw_cur = ca_render_server_hw_cursor_available();
    int dirty = 0;
    int cx, cy, hx, hy, vis;
    pthread_mutex_lock(&g_wlock);
    cx = g_cursor_x;
    cy = g_cursor_y;
    hx = g_cursor_hx;
    hy = g_cursor_hy;
    vis = g_cursor_visible;
    if (!hw_cur) {
        mark_cursor_dirty(cx, cy);
        dirty = 1;
    }
    pthread_mutex_unlock(&g_wlock);
    if (hw_cur)
        ca_render_server_hw_cursor_update(cx, cy, hx, hy, vis);
    else if (dirty)
        ca_damage_notify();
}

static int sls_pointer_update_hover_shape_locked(int32_t nx, int32_t ny, int *dirty_io,
                                                 uint32_t *out_shape);

static void handle_cursor_set(mach_msg_header_t *h, struct sconn *conn) {
    ca_msg_cursor_set_req_t *req = (ca_msg_cursor_set_req_t *)h;
    if (h->msgh_size < sizeof(*req))
        return;
    int hw_cur = ca_render_server_hw_cursor_available();
    int32_t cx, cy, hx, hy;
    int vis;
    int is_shape_cmd = (req->width == 1u && req->height == 1u && req->hot_x < 0 && req->hot_y < 0);
    int has_custom = (!is_shape_cmd && req->width > 0 && req->height > 0 &&
                      req->width <= CA_CURSOR_MAX && req->height <= CA_CURSOR_MAX);
    uint32_t req_shape = CA_CURSOR_ARROW;
    if (is_shape_cmd) {
        int32_t decoded = -req->hot_x - 1;
        if (decoded >= (int32_t)CA_CURSOR_ARROW && decoded <= (int32_t)CA_CURSOR_RESIZE_NESW)
            req_shape = (uint32_t)decoded;
    }
    pthread_mutex_lock(&g_wlock);
    if (!hw_cur)
        mark_cursor_dirty(g_cursor_x, g_cursor_y);
    if (is_shape_cmd) {
        g_cursor_bw = 0;
        g_cursor_bh = 0;
        g_app_cursor_shape = req_shape;
        g_app_cursor_owner_conn = (req_shape != CA_CURSOR_ARROW) ? conn : NULL;
        g_cursor_shape = req_shape;
        (void)sls_pointer_update_hover_shape_locked(g_cursor_x, g_cursor_y, NULL, &req_shape);
    } else if (has_custom) {
        g_cursor_bw = (int)req->width;
        g_cursor_bh = (int)req->height;
        g_cursor_hx = req->hot_x;
        g_cursor_hy = req->hot_y;
        g_app_cursor_owner_conn = conn;
        memcpy(g_cursor_bitmap, req->pixels, (size_t)g_cursor_bw * (size_t)g_cursor_bh * 4);
        /* A custom bitmap is the app cursor until a resize border overrides it. */
        g_cursor_shape = g_app_cursor_shape;
    }
    if (req->visible != 0xffffffffu) {
        if (conn != NULL) {
            if (req->visible == 0) {
                if (conn->cursor_hide_count < 0x7fffffff)
                    conn->cursor_hide_count++;
                if (g_cursor_hide_count < 0x7fffffff)
                    g_cursor_hide_count++;
            } else {
                if (conn->cursor_hide_count > 0)
                    conn->cursor_hide_count--;
                if (g_cursor_hide_count > 0)
                    g_cursor_hide_count--;
            }
            (void)cursor_visibility_recompute_locked();
        } else {
            /* Messages sent straight to the service port have no client
             * connection to own the hide; keep the direct set behaviour. */
            g_cursor_hide_count = req->visible ? 0 : 1;
            (void)cursor_visibility_recompute_locked();
        }
    }
    cx = g_cursor_x;
    cy = g_cursor_y;
    hx = g_cursor_hx;
    hy = g_cursor_hy;
    vis = g_cursor_visible;
    if (!hw_cur)
        mark_cursor_dirty(g_cursor_x, g_cursor_y);
    pthread_mutex_unlock(&g_wlock);
    if (hw_cur) {
        if (is_shape_cmd) {
            (void)ca_render_server_hw_cursor_set_shape(req_shape, &hx, &hy);
            pthread_mutex_lock(&g_wlock);
            g_cursor_hx = hx;
            g_cursor_hy = hy;
            pthread_mutex_unlock(&g_wlock);
        } else if (has_custom) {
            (void)ca_render_server_hw_cursor_set_bitmap(req->pixels, req->width, req->height, hx,
                                                        hy);
            float scale = 1.0f;
            ca_render_server_get_display_metrics(NULL, NULL, NULL, &scale);
            if (scale >= 1.5f && req->width <= 32u && req->height <= 32u) {
                hx = (hx > 0 ? hx : 0) * 2;
                hy = (hy > 0 ? hy : 0) * 2;
                pthread_mutex_lock(&g_wlock);
                g_cursor_hx = hx;
                g_cursor_hy = hy;
                pthread_mutex_unlock(&g_wlock);
            }
        }
        ca_render_server_hw_cursor_update(cx, cy, hx, hy, vis);
    } else {
        ca_damage_notify();
    }
}

static void handle_32016(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x24u);
    if (err != 0) {
        reply_retcode(reply_port, 32016, err);
        return;
    }
    uint32_t cid = ((uint32_t *)h)[8];
    int changed = 0;
    int32_t ret = SL_WIRE_ERR_FAILURE;
    pthread_mutex_lock(&g_wlock);
    struct sconn *c = sconn_find_cid_locked(cid);
    if (c != NULL) {
        if (c->cursor_hide_count < 0x7fffffff)
            c->cursor_hide_count++;
        if (g_cursor_hide_count < 0x7fffffff)
            g_cursor_hide_count++;
        changed = cursor_visibility_recompute_locked();
        ret = 0;
    }
    pthread_mutex_unlock(&g_wlock);
    cursor_visibility_apply(changed);
    reply_retcode(reply_port, 32016, ret);
}

static void handle_32017(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 32017, err);
        return;
    }
    uint32_t cid = ((uint32_t *)h)[8];
    int force = (int)((const uint8_t *)h)[0x24];
    int changed = 0;
    pthread_mutex_lock(&g_wlock);
    struct sconn *c = sconn_find_cid_locked(cid);
    if (c != NULL) {
        if (force) {
            c->cursor_hide_count = 0;
            g_cursor_hide_count = 0;
            g_cursor_obscured = 0;
        } else {
            if (c->cursor_hide_count > 0)
                c->cursor_hide_count--;
            if (g_cursor_hide_count > 0)
                g_cursor_hide_count--;
        }
        changed = cursor_visibility_recompute_locked();
    }
    pthread_mutex_unlock(&g_wlock);
    cursor_visibility_apply(changed);
    reply_retcode(reply_port, 32017, 0);
}

static void handle_32018(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x24u);
    if (err != 0) {
        reply_retcode(reply_port, 32018, err);
        return;
    }
    uint32_t cid = ((uint32_t *)h)[8];
    int changed = 0;
    int32_t ret = SL_WIRE_ERR_ILLEGAL_ARG;
    pthread_mutex_lock(&g_wlock);
    struct sconn *c = sconn_find_cid_locked(cid);
    if (c != NULL) {
        c->cursor_obscured = 1;
        if (!g_cursor_obscured) {
            g_cursor_obscured = 1;
            changed = cursor_visibility_recompute_locked();
        } else {
            (void)cursor_visibility_recompute_locked();
        }
        ret = 0;
    }
    pthread_mutex_unlock(&g_wlock);
    cursor_visibility_apply(changed);
    reply_retcode(reply_port, 32018, ret);
}

static void handle_32019(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x24u);
    if (err != 0) {
        reply_retcode(reply_port, 32019, err);
        return;
    }
    uint32_t cid = ((uint32_t *)h)[8];
    int changed = 0;
    pthread_mutex_lock(&g_wlock);
    struct sconn *c = sconn_find_cid_locked(cid);
    if (c != NULL && c->cursor_obscured) {
        c->cursor_obscured = 0;
        if (g_cursor_obscured) {
            g_cursor_obscured = 0;
            changed = cursor_visibility_recompute_locked();
        }
    }
    pthread_mutex_unlock(&g_wlock);
    cursor_visibility_apply(changed);
    reply_retcode(reply_port, 32019, 0);
}

static void handle_win_get_state(mach_port_t reply_port, mach_msg_header_t *h) {
    ca_msg_win_get_state_req_t *req = (ca_msg_win_get_state_req_t *)h;
    ca_msg_win_state_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
    rep.header.msgh_size = sizeof(rep);
    rep.header.msgh_remote_port = reply_port;
    rep.header.msgh_id = CA_MSG_WIN_GET_STATE + 100;

    pthread_mutex_lock(&g_wlock);
    struct swin *s = req->wid ? swin_find(req->wid) : NULL;
    if (req->wid != 0 && s == NULL) {
        rep.status = 1000;
    } else {
        rep.status = 0;
        if (s != NULL) {
            rep.wid = s->wid;
            rep.x = s->x;
            rep.y = s->y;
            rep.w = s->w;
            rep.h = s->h;
            rep.onscreen = (uint32_t)s->onscreen;
            rep.titled = (uint32_t)s->titled;
            rep.focused = (s->wid == g_focused_wid) ? 1u : 0u;
            rep.closed_by_wm = (uint32_t)s->closed_by_wm;
            rep.z_order = s->z_order;
            rep.live_resizing = (uint32_t)s->live_resizing;
        }
        uint32_t live_btn = g_cursor_btn;
        if (g_modal_grab.swallow_until_up ||
            (g_modal_grab.active && req->wid != 0 && s != NULL && s->conn != g_modal_grab_conn)) {
            live_btn = g_cursor_btn & ~3u;
        } else if (req->wid != 0 && ((g_drag_wid != 0 && g_drag_wid != req->wid) ||
                                     (g_resize_wid != 0 && g_resize_wid != req->wid) ||
                                     (g_grab_wid != 0 && g_grab_wid != req->wid))) {
            live_btn = g_cursor_btn & ~1u;
        }
        (void)sls_ptr_queue_pop_or_live(&g_ptr_transitions, req->wid, g_cursor_x, g_cursor_y,
                                        live_btn, (uint32_t)g_event_seq, &rep.cursor_x,
                                        &rep.cursor_y, &rep.cursor_btn, &rep.event_seq);
        rep.focused_wid = g_focused_wid;
        struct swin *fw = g_focused_wid ? swin_find(g_focused_wid) : NULL;
        if (fw != NULL && fw->onscreen && fw->title[0] != '\0')
            strncpy(rep.active_title, fw->title, CA_TITLE_MAX - 1);
        else if (g_active_title_override[0] != '\0')
            strncpy(rep.active_title, g_active_title_override, CA_TITLE_MAX - 1);
        else
            strncpy(rep.active_title, "Desktop", CA_TITLE_MAX - 1);
        rep.hover_button =
            (s != NULL) ? ((s->wid == g_hover_traffic_wid) ? (uint32_t)g_hover_traffic_part : 0u)
                        : (uint32_t)g_hover_traffic_part;
        rep.pressed_button =
            (s != NULL)
                ? ((s->wid == g_pressed_traffic_wid) ? (uint32_t)g_pressed_traffic_part : 0u)
                : (uint32_t)g_pressed_traffic_part;
    }
    pthread_mutex_unlock(&g_wlock);

    (void)ca_send_mach_reply(&rep.header, sizeof(rep), "W6SKY");
}

static void sls_pointer_fill_rep(ca_msg_desktop_ctrl_rep_t *rep, pid_t sender_pid, int fill_input) {
    uint32_t buttons = 0;
    uint64_t flags = 0;
    uint64_t keys[2] = {0, 0};
    uint32_t restricted = 0;
    int32_t owner_pid = 0;
    int32_t cursor_x = 0, cursor_y = 0, delta_x = 0, delta_y = 0;
    uint32_t associated = 1;
    sls_input_read_published(&buttons, &flags, keys, &restricted, &owner_pid, &cursor_x, &cursor_y,
                             &delta_x, &delta_y, &associated);
    if (fill_input) {
        if (restricted && (sender_pid <= 0 || owner_pid <= 0 || sender_pid != owner_pid)) {
            buttons = 0;
            flags = 0;
            keys[0] = 0;
            keys[1] = 0;
        }
        rep->input_buttons = buttons;
        rep->input_flags = flags;
        rep->input_keys[0] = keys[0];
        rep->input_keys[1] = keys[1];
    }
    uint32_t dw = 0, dh = 0;
    float scale = 1.0f;
    ca_render_server_get_display_metrics(NULL, &dw, &dh, &scale);
    if (scale < 1.0f)
        scale = 1.0f;
    if (dw == 0)
        dw = CA_DEFAULT_DISP_WIDTH;
    if (dh == 0)
        dh = CA_DEFAULT_DISP_HEIGHT;
    rep->disp_width = dw;
    rep->disp_height = dh;
    rep->cursor_x = cursor_x;
    rep->cursor_y = cursor_y;
    rep->cursor_x_pt = (float)cursor_x / scale;
    rep->cursor_y_pt = (float)cursor_y / scale;
    rep->backing_scale = scale;
    rep->mouse_delta_x = delta_x;
    rep->mouse_delta_y = delta_y;
    rep->pointer_associated = associated;
}

static void handle_desktop_control(mach_port_t reply_port, mach_msg_header_t *h,
                                   struct sconn *conn) {
    ca_msg_desktop_ctrl_req_t *req = (ca_msg_desktop_ctrl_req_t *)h;
    ca_msg_desktop_ctrl_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
    rep.header.msgh_size = sizeof(rep);
    rep.header.msgh_remote_port = reply_port;
    rep.header.msgh_id = CA_MSG_DESKTOP_CONTROL + 100;

    if (req->action == CA_DESKTOP_ACT_INPUT_STATE) {
        /* Poll fast path: read only the seqlock-published snapshot so a
         * client polling in a loop never contends with the HID input path. */
        rep.status = 0;
        sls_pointer_fill_rep(&rep, extract_sender_pid(h), 1);
        (void)ca_send_mach_reply(&rep.header, sizeof(rep), "W6SKY");
        return;
    }
    if (req->action == CA_DESKTOP_ACT_POINTER_WARP ||
        req->action == CA_DESKTOP_ACT_POINTER_ASSOCIATE) {
        int32_t status = 0;
        if (h->msgh_size < offsetof(ca_msg_desktop_ctrl_req_t, arg_i) + sizeof(req->arg_i)) {
            status = 1001;
        } else if (req->action == CA_DESKTOP_ACT_POINTER_WARP) {
            if (!isfinite(req->arg_x) || !isfinite(req->arg_y))
                status = 1001;
            else
                status = sls_pointer_warp_points(req->arg_x, req->arg_y);
        } else {
            sls_pointer_set_associated(req->arg_i != 0, conn, extract_sender_pid(h));
        }
        rep.status = status;
        if (status == 0)
            sls_pointer_fill_rep(&rep, extract_sender_pid(h), 1);
        (void)ca_send_mach_reply(&rep.header, sizeof(rep), "W6SKY");
        return;
    }

    uint32_t init_dw = 0, init_dh = 0;
    if (req->action == CA_DESKTOP_ACT_LOGIN_SCREEN || req->action == CA_DESKTOP_ACT_SESSION_READY)
        ca_render_server_get_display_size(&init_dw, &init_dh);

    int sync_present = 0;
    int async_notify = 0;
    pthread_mutex_lock(&g_wlock);
    if (!g_cursor_initialized && init_dw > 0 && init_dh > 0) {
        g_cursor_x = (int32_t)(init_dw / 2);
        g_cursor_y = (int32_t)(init_dh / 2);
        g_cursor_initialized = 1;
        sls_input_publish_locked();
    }
    if (req->action == CA_DESKTOP_ACT_LOGIN_SCREEN) {
        g_login_mode = 1;
        g_session_ready = 0;
        (void)sls_pointer_reassociate_locked();
        sls_input_publish_locked();
        ca_damage_mark_full();
        sync_present = 1;
        SKY_LOG_INFO("login screen active cursor=%d,%d", g_cursor_x, g_cursor_y);
    } else if (req->action == CA_DESKTOP_ACT_SESSION_READY) {
        int was_ready = g_session_ready;
        int label_changed = 0;
        g_login_mode = 0;
        g_session_ready = 1;
        sls_input_publish_locked();
        if (req->label[0] != '\0') {
            char nl[CA_TITLE_MAX];
            memcpy(nl, req->label, CA_TITLE_MAX);
            nl[CA_TITLE_MAX - 1] = '\0';
            if (strcmp(g_active_title_override, nl) != 0) {
                memcpy(g_active_title_override, nl, CA_TITLE_MAX);
                label_changed = 1;
            }
        }
        if (!was_ready) {
            ca_damage_mark_full();
            sync_present = 1;
            SKY_LOG_INFO("desktop session ready label=%s cursor=%d,%d", g_active_title_override,
                         g_cursor_x, g_cursor_y);
        } else if (label_changed) {
            uint32_t dw = 0, dh = 0;
            ca_render_server_get_display_size(&dw, &dh);
            int32_t mb_h = ca_render_server_get_menubar_height();
            int32_t band_w = (mb_h > 32) ? 960 : 480;
            if (dw > 0 && (int32_t)dw < band_w)
                band_w = (int32_t)dw;
            ca_damage_mark_rect(0, 0, band_w, mb_h);
            async_notify = 1;
        }
    } else if (req->action == CA_DESKTOP_ACT_TICK) {
        /* Damage-driven: wake compositor only if HH:MM clock rolled over */
        async_notify = 1;
    }
    rep.session_ready = (uint32_t)g_session_ready;
    rep.focused_wid = g_focused_wid;
    pthread_mutex_unlock(&g_wlock);

    if (req->action == CA_DESKTOP_ACT_TICK) {
        swin_reap_idle_prev_surfaces(sky_mono_ns());
        if (!ca_render_server_check_clock_dirty())
            async_notify = 0;
    }

    if (sync_present) {
        ca_render_server_composite_dirty(&rep.present_seq, &rep.frame_crc, &rep.disp_width,
                                         &rep.disp_height);
    } else {
        if (async_notify)
            ca_damage_notify();
        ca_render_server_get_fast_present_info(&rep.present_seq, &rep.frame_crc, &rep.disp_width,
                                               &rep.disp_height);
    }
    rep.status = 0;
    sls_pointer_fill_rep(&rep, 0, 0);
    (void)ca_send_mach_reply(&rep.header, sizeof(rep), "W6SKY");
}

static void handle_win_list(mach_port_t reply_port, mach_msg_header_t *h) {
    const ca_msg_win_list_req_t *req = (const ca_msg_win_list_req_t *)h;
    int for_input = h->msgh_size >= sizeof(mach_msg_header_t) + sizeof(uint32_t) &&
                    (req->flags & CA_WIN_LIST_FOR_INPUT) != 0u;
    int has_query_point = for_input && h->msgh_size >= sizeof(*req) &&
                          (req->flags & CA_WIN_LIST_HAS_QUERY_POINT) != 0u;
    int32_t query_x = has_query_point ? req->query_x : 0;
    int32_t query_y = has_query_point ? req->query_y : 0;
    uint32_t disp_w = 0, disp_h = 0;
    if (for_input) {
        ca_render_server_get_display_size(&disp_w, &disp_h);
        if (disp_w == 0)
            disp_w = CA_DEFAULT_DISP_WIDTH;
        if (disp_h == 0)
            disp_h = CA_DEFAULT_DISP_HEIGHT;
    }
    ca_msg_win_list_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
    rep.header.msgh_size = sizeof(rep);
    rep.header.msgh_remote_port = reply_port;
    rep.header.msgh_id = CA_MSG_WIN_LIST + 100;

    pthread_mutex_lock(&g_wlock);
    rep.focused_wid = g_focused_wid;
    sls_winlist_source_t src[MAX_WIN];
    wm_collect_winlist_sources_locked(src);
    int press_hidden = for_input ? wm_press_window_hidden_locked() : 0;
    rep.count = sls_build_win_list_entries(
        src, MAX_WIN, g_focused_wid, for_input, has_query_point, query_x, query_y, disp_w, disp_h,
        &g_modal_grab, sky_mono_ns(), press_hidden, &g_press_win, rep.wins, CA_WIN_LIST_MAX);
    rep.status = 0;
    pthread_mutex_unlock(&g_wlock);

    (void)ca_send_mach_reply(&rep.header, sizeof(rep), "W6SKY");
}

/* Raise all onscreen same-level (normal 0, floating 3, modal 8, ...) windows
 * belonging to s->conn, placing s strictly topmost among windows at s->level.
 * Levels are never rewritten: floating panels (3), alerts/modals (8), popups
 * and negative levels keep their stacking band, so raising another app's
 * normal windows never pulls an alert or floating panel below normal. */
static void wm_raise_app_windows_locked(struct swin *s) {
    if (s == NULL)
        return;
    if (!s->menubar_extra && s->level < 20 && s->conn != NULL) {
        for (int i = 0; i < MAX_WIN; i++) {
            struct swin *w = &g_wins[i];
            if (!w->used || w == s || w->conn != s->conn)
                continue;
            if (!w->onscreen || w->minimized || w->closed_by_wm)
                continue;
            if (w->menubar_extra || w->level != s->level)
                continue;
            w->z_order = ++g_next_z;
            mark_win_dirty_locked(w);
        }
    }
    s->z_order = ++g_next_z;
    mark_win_dirty_locked(s);
}

/* Verify focused window s is strictly topmost among onscreen windows in its own
 * level band; if a same-level window sits above it, re-raise s and return 1.
 * Higher bands (floating panels 3, modal alerts 8, popups) are legitimately above. */
static int wm_ensure_focused_topmost_locked(struct swin *s) {
    if (s == NULL || !s->onscreen || s->minimized || s->closed_by_wm || s->menubar_extra ||
        s->level >= 20)
        return 0;
    for (int i = 0; i < MAX_WIN; i++) {
        const struct swin *w = &g_wins[i];
        if (!w->used || w == s || !w->onscreen || w->minimized || w->closed_by_wm)
            continue;
        if (w->menubar_extra || w->surface == NULL || w->level != s->level)
            continue;
        if (w->z_order >= s->z_order) {
            wm_raise_app_windows_locked(s);
            return 1;
        }
    }
    return 0;
}

static void handle_win_activate(mach_port_t reply_port, mach_msg_header_t *h) {
    ca_msg_win_activate_req_t *req = (ca_msg_win_activate_req_t *)h;
    ca_msg_win_activate_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
    rep.header.msgh_size = sizeof(rep);
    rep.header.msgh_remote_port = reply_port;
    rep.header.msgh_id = CA_MSG_WIN_ACTIVATE + 100;

    int dirty = 0;
    struct sconn *target_conn = NULL;
    pthread_mutex_lock(&g_wlock);
    sls_winlist_snapshot_t wl_before, wl_after;
    wm_winlist_snapshot_locked(&wl_before);
    struct swin *s = (req->wid != 0) ? swin_find(req->wid) : NULL;
    if (s == NULL && req->title[0] != '\0') {
        size_t tlen = strlen(req->title);
        sls_zorder_item_t cands[MAX_WIN];
        int matched[MAX_WIN];
        memset(cands, 0, sizeof(cands));
        memset(matched, 0, sizeof(matched));
        for (int i = 0; i < MAX_WIN; i++) {
            if (!g_wins[i].used || g_wins[i].surface == NULL || g_wins[i].closed_by_wm)
                continue;
            cands[i] = (sls_zorder_item_t){.wid = g_wins[i].wid,
                                           .level = g_wins[i].level,
                                           .z_order = g_wins[i].z_order,
                                           .onscreen = g_wins[i].onscreen,
                                           .minimized = g_wins[i].minimized,
                                           .closed_by_wm = g_wins[i].closed_by_wm,
                                           .menubar_extra = g_wins[i].menubar_extra,
                                           .has_surface = 1};
            if (strncasecmp(g_wins[i].title, req->title, tlen) == 0)
                matched[i] = 1;
        }
        int best = sls_select_activate_candidate(cands, matched, MAX_WIN);
        if (best < 0) {
            memset(matched, 0, sizeof(matched));
            for (int i = 0; i < MAX_WIN; i++) {
                if (!g_wins[i].used || g_wins[i].surface == NULL || g_wins[i].closed_by_wm)
                    continue;
                if (g_wins[i].conn != NULL && g_wins[i].conn->app_name[0] != '\0' &&
                    (strncasecmp(g_wins[i].conn->app_name, req->title, tlen) == 0 ||
                     strcasestr(g_wins[i].conn->app_name, req->title) != NULL)) {
                    matched[i] = 1;
                }
            }
            best = sls_select_activate_candidate(cands, matched, MAX_WIN);
        }
        if (best >= 0)
            s = &g_wins[best];
    }
    if (s != NULL) {
        uint32_t old_fwid = g_focused_wid;
        struct swin *shield = wm_active_shield_locked();
        if (shield != NULL && s->level < CA_SHIELDING_WINDOW_LEVEL) {
            g_shield_blocked_events++;
            rep.status = 0;
            rep.wid = s->wid;
            rep.focused_wid = shield->wid;
        } else if (req->unminimize && s->minimized) {
            uint32_t dw = 0, dh = 0;
            ca_render_server_get_display_size(&dw, &dh);
            s->minimized = 0;
            s->closed_by_wm = 0;
            s->onscreen = 0;
            wm_raise_app_windows_locked(s);
            start_window_anim_locked(s, dw, dh, 1);
            dirty = 1;
            target_conn = s->conn;
            rep.status = 0;
            rep.wid = s->wid;
            rep.focused_wid = s->wid;
        } else if (s->minimized) {
            /* P2-LIVE-60: Never unminimize without explicit req->unminimize. */
            rep.status = 0;
            rep.wid = s->wid;
            rep.focused_wid = g_focused_wid;
        } else {
            s->onscreen = 1;
            s->minimized = 0;
            s->closed_by_wm = 0;
            wm_raise_app_windows_locked(s);
            g_focused_wid = s->wid;
            g_key_wid = s->wid;
            sls_pointer_note_focus_locked();
            mark_focus_transition_locked(old_fwid, g_focused_wid);
            dirty = 1;
            target_conn = s->conn;
            rep.status = 0;
            rep.wid = s->wid;
            rep.focused_wid = g_focused_wid;
        }
    } else {
        rep.status = 1000;
        rep.focused_wid = g_focused_wid;
    }
    wm_winlist_snapshot_locked(&wl_after);
    int pub_focus = sls_focus_notify_needed_locked();
    int pub_shield = sls_shield_notify_needed_locked();
    int pub_winlist = sls_winlist_snapshot_changed(&wl_before, &wl_after);
    pthread_mutex_unlock(&g_wlock);
    if (pub_focus)
        sls_focus_notify_publish();
    if (pub_shield)
        sls_shield_notify_publish();
    if (pub_winlist)
        sls_window_list_notify_publish();

    if (dirty) {
        ca_damage_notify();
        if (target_conn != NULL)
            deliver_event_target(target_conn);
    }
    (void)ca_send_mach_reply(&rep.header, sizeof(rep), "W6SKY");
}

static void handle_win_wm_action(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    ca_msg_wm_action_req_t *req = (ca_msg_wm_action_req_t *)h;
    ca_msg_win_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    int dirty = 0;
    int pub_winlist = 0;
    int pub_winlist_force = 0;
    int pub_menubar = 0;
    IOSurfaceRef drop_prev = NULL;
    struct sconn *wake_conn = NULL;
    uint32_t dismissed_grab_wid = 0u;
    uint32_t dismissed_grab_reason = CA_GRAB_DISMISS_NONE;
    struct sconn *dismiss_wake_conn = NULL;

    uint32_t disp_w = 0, disp_h = 0;
    ca_render_server_get_display_size(&disp_w, &disp_h);
    if (disp_w == 0)
        disp_w = CA_DEFAULT_DISP_WIDTH;
    if (disp_h == 0)
        disp_h = CA_DEFAULT_DISP_HEIGHT;

    pthread_mutex_lock(&g_wlock);
    sls_winlist_snapshot_t wl_before, wl_after;
    wm_winlist_snapshot_locked(&wl_before);
    struct swin *s = req->wid ? swin_find(req->wid) : NULL;
    uint32_t old_fwid = g_focused_wid;
    rep.status = 0;

    switch (req->action) {
    case CA_WM_ACT_MINIMIZE:
        if (s == NULL) {
            rep.status = 1000;
            break;
        }
        if (s->onscreen) {
            start_minimize_anim_locked(s, disp_w, disp_h);
            mark_win_dirty_locked(s);
        }
        s->onscreen = 0;
        s->minimized = 1;
        if (s->prev_surface != NULL) {
            drop_prev = s->prev_surface;
            s->prev_surface = NULL;
        }
        if (g_resize_wid == s->wid) {
            s->live_resizing = 0;
            s->resize_blit_latched = 0;
        }
        wm_clear_window_pointer_state_locked(s->wid);
        if (sls_modal_grab_on_window_hidden(&g_modal_grab, s->wid, &dismissed_grab_wid)) {
            g_modal_grab_conn = NULL;
            dismissed_grab_reason = CA_GRAB_DISMISS_WINDOW_CLOSED;
        }
        wm_recompute_focus_locked();
        dirty = 1;
        break;
    case CA_WM_ACT_DEMINIATURIZE:
        if (s == NULL) {
            rep.status = 1000;
            break;
        }
        if (s->minimized || !s->onscreen) {
            s->minimized = 0;
            s->closed_by_wm = 0;
            s->onscreen = 0;
            if (!s->menubar_extra && s->level < 0)
                s->level = 0;
            s->z_order = ++g_next_z;
            start_window_anim_locked(s, disp_w, disp_h, 1);
            dirty = 1;
            wake_conn = s->conn;
        } else {
            wm_raise_app_windows_locked(s);
            wm_recompute_focus_locked();
            dirty = 1;
            wake_conn = s->conn;
        }
        break;
    case CA_WM_ACT_ZOOM:
        if (s == NULL) {
            rep.status = 1000;
            break;
        }
        wm_toggle_zoom_locked(s, disp_w, disp_h);
        dirty = 1;
        wake_conn = s->conn;
        break;
    case CA_WM_ACT_FOCUS:
        if (s == NULL) {
            rep.status = 1000;
            break;
        }
        if (wm_active_shield_locked() != NULL && s->level < CA_SHIELDING_WINDOW_LEVEL) {
            g_shield_blocked_events++;
            break;
        }
        s->minimized = 0;
        s->onscreen = 1;
        wm_raise_app_windows_locked(s);
        g_focused_wid = s->wid;
        g_key_wid = s->wid;
        sls_pointer_note_focus_locked();
        dirty = 1;
        wake_conn = s->conn;
        break;
    case CA_WM_ACT_SET_KEY:
        if (s == NULL) {
            rep.status = 1000;
            break;
        }
        if (s->onscreen && !s->closed_by_wm && !s->minimized && !s->menubar_extra &&
            s->level < 20) {
            struct swin *shield = wm_active_shield_locked();
            sl_focus_plan_t plan =
                sl_focus_plan_set_key(old_fwid, shield != NULL ? shield->wid : 0u, s->wid, 1);
            if (plan.record_key)
                g_key_wid = plan.key_wid;
            if (plan.action == SL_FOCUS_SET && g_focused_wid != plan.focus_wid) {
                g_focused_wid = plan.focus_wid;
                sls_pointer_note_focus_locked();
                mark_focus_transition_locked(old_fwid, g_focused_wid);
                dirty = 1;
            }
            wake_conn = s->conn;
        }
        break;
    case CA_WM_ACT_SET_APP_MENU:
        if (s != NULL && s->conn != NULL) {
            const char *sep = strchr(req->text, '|');
            if (sep != NULL) {
                size_t alen = (size_t)(sep - req->text);
                if (alen >= CA_TITLE_MAX)
                    alen = CA_TITLE_MAX - 1;
                memcpy(s->conn->app_name, req->text, alen);
                s->conn->app_name[alen] = '\0';
                strncpy(s->conn->menu_items, sep + 1, CA_MENU_ITEMS_MAX - 1);
                s->conn->menu_items[CA_MENU_ITEMS_MAX - 1] = '\0';
            } else if (req->text[0] != '\0') {
                strncpy(s->conn->app_name, req->text, CA_TITLE_MAX - 1);
                s->conn->app_name[CA_TITLE_MAX - 1] = '\0';
            }
            pub_menubar = 1;
            if (s->wid == g_focused_wid) {
                uint32_t dw = 0, dh = 0;
                ca_render_server_get_display_size(&dw, &dh);
                int32_t mb_h = ca_render_server_get_menubar_height();
                int32_t band_w = (mb_h > 32) ? 960 : 480;
                if (dw > 0 && (int32_t)dw < band_w)
                    band_w = (int32_t)dw;
                ca_damage_mark_rect(0, 0, band_w, mb_h);
                dirty = 1;
            }
        } else {
            rep.status = 1000;
        }
        break;
    case CA_WM_ACT_RESIZE:
        if (s == NULL) {
            rep.status = 1000;
            break;
        }
        if (req->w > 0 && req->h > 0) {
            int32_t cw = req->w;
            int32_t ch = req->h;
            sls_clamp_win_size(&cw, &ch, s->min_w, s->min_h, s->max_w, s->max_h);
            int32_t ox = s->x, oy = s->y, ow = s->w, oh = s->h;
            sls_arm_resize_blit_for_shape_locked(s, cw, ch);
            s->x = req->x;
            s->y = sls_clamp_win_y(req->y, cw, ch, s->titled, s->menubar_extra, s->level);
            s->w = cw;
            s->h = ch;
            s->zoomed = 0;
            s->resize_seq++;
            mark_win_move_dirty_locked(s, ox, oy, ow, oh);
            dirty = 1;
            wake_conn = s->conn;
        } else {
            rep.status = -1;
        }
        break;
    case CA_WM_ACT_SWITCHER_OPEN:
        if (wm_active_shield_locked() != NULL) {
            g_switcher.active = 0;
            g_switcher.suppress_tab_up = 0;
            g_switcher.suppress_esc_up = 0;
            g_shield_blocked_events++;
            break;
        }
        wm_collect_switcher_apps_locked();
        if (g_switcher.count > 0) {
            if (!g_switcher.active) {
                g_switcher.active = 1;
                g_switcher.selected = (g_switcher.count > 1) ? 1 : 0;
            } else {
                g_switcher.selected = (g_switcher.selected + 1) % g_switcher.count;
            }
            wm_mark_switcher_dirty_locked();
            dirty = 1;
        }
        break;
    case CA_WM_ACT_SWITCHER_COMMIT:
        wake_conn = wm_commit_switcher_locked(1);
        dirty = 1;
        break;
    case CA_WM_ACT_SWITCHER_CANCEL:
        if (g_switcher.active) {
            g_switcher.active = 0;
            g_switcher.suppress_tab_up = 0;
            g_switcher.suppress_esc_up = 0;
            wm_mark_switcher_dirty_locked();
            dirty = 1;
        }
        break;
    case CA_WM_ACT_SET_DOCK_RECT:
        g_dock_x = req->x;
        g_dock_y = req->y;
        g_dock_w = req->w;
        g_dock_h = req->h;
        break;
    case CA_WM_ACT_SET_APPEARANCE: {
        int new_dark = (req->x || req->w) ? 1 : 0;
        if (new_dark != g_dark_mode) {
            g_dark_mode = new_dark;
            /* Wallpaper is appearance-invariant; dirty the menu bar plus only
             * windows whose chrome/backdrop the server renders.  CSD opaque
             * clients repaint their own surface on the appearance notification,
             * which damages that content region precisely (#149). */
            ca_damage_mark_rect(0, 0, (int32_t)disp_w, ca_render_server_get_menubar_height());
            for (int i = 0; i < MAX_WIN; i++) {
                struct swin *w = &g_wins[i];
                if (!w->used || !w->onscreen || w->surface == NULL || w->menubar_extra)
                    continue;
                int has_backdrop = (w->backdrop_material > SL_BACKDROP_MATERIAL_NONE &&
                                    w->backdrop_material <= SL_BACKDROP_MATERIAL_MAX);
                if (w->titled || has_backdrop)
                    mark_win_frame_dirty_locked(w);
            }
            if (g_switcher.active)
                wm_mark_switcher_dirty_locked();
            dirty = 1;
        }
        break;
    }
    case CA_WM_ACT_SET_ACTIVATION_POLICY:
        if (conn == NULL || req->w < 0 || req->w > 2) {
            rep.status = 1001;
            break;
        }
        if (conn->activation_policy != (int32_t)req->w) {
            conn->activation_policy = (int32_t)req->w;
            /* Dock rebuilds its tiles on window-list changes; publish one so
             * runtime setActivationPolicy: updates tile visibility promptly. */
            pub_winlist_force = 1;
        }
        break;
    case CA_WM_ACT_SET_CURSOR_SHAPE: {
        int hw_cur = ca_render_server_hw_cursor_available();
        if (!hw_cur)
            mark_cursor_dirty(g_cursor_x, g_cursor_y);
        g_cursor_shape = (uint32_t)req->x;
        if (g_cursor_shape > CA_CURSOR_RESIZE_NESW)
            g_cursor_shape = CA_CURSOR_ARROW;
        g_app_cursor_shape = g_cursor_shape;
        if (hw_cur) {
            uint32_t sh = g_cursor_shape;
            int32_t cx = g_cursor_x, cy = g_cursor_y;
            int32_t hx = g_cursor_hx, hy = g_cursor_hy;
            int vis = g_cursor_visible;
            pthread_mutex_unlock(&g_wlock);
            (void)ca_render_server_hw_cursor_set_shape(sh, &hx, &hy);
            pthread_mutex_lock(&g_wlock);
            g_cursor_hx = hx;
            g_cursor_hy = hy;
            pthread_mutex_unlock(&g_wlock);
            ca_render_server_hw_cursor_update(cx, cy, hx, hy, vis);
            send_win_reply(reply_port, CA_MSG_WIN_WM_ACTION, &rep);
            return;
        }
        mark_cursor_dirty(g_cursor_x, g_cursor_y);
        dirty = 1;
        break;
    }
    case CA_WM_ACT_SESSION_RESET: {
        /* Atomic zero-flicker logout teardown: destroy all non-shield user windows
         * and surfaces, dirtying only their bounds (no full-screen black clear). */
        IOSurfaceRef to_rel[MAX_WIN * 2 + 1];
        int nrel = 0;
        uint32_t swept = 0;
        if (g_min_anim_active) {
            int ax, ay, aw, ah;
            min_anim_rect_at(g_min_progress, &ax, &ay, &aw, &ah);
            ca_damage_mark_rect(ax - 4, ay - 4, ax + aw + 4, ay + ah + 4);
            g_min_anim_active = 0;
            g_min_anim_wid = 0;
            g_min_anim_reverse = 0;
            if (g_min_anim_surface != NULL) {
                to_rel[nrel++] = g_min_anim_surface;
                g_min_anim_surface = NULL;
            }
            dirty = 1;
        }
        if (g_switcher.active) {
            g_switcher.active = 0;
            g_switcher.suppress_tab_up = 0;
            g_switcher.suppress_esc_up = 0;
            wm_mark_switcher_dirty_locked();
            dirty = 1;
        }
        g_drag_wid = 0;
        g_resize_wid = 0;
        g_hover_traffic_wid = 0;
        g_hover_traffic_part = 0;
        g_pressed_traffic_wid = 0;
        g_pressed_traffic_part = 0;
        g_pointer_associated = 1;
        g_pointer_disassoc_conn = NULL;
        g_pointer_disassoc_focus_wid = 0;
        g_pointer_delta_x = 0;
        g_pointer_delta_y = 0;
        g_abs_has_last = 0;
        sls_input_publish_locked();
        wm_clear_grab_locked();
        if (sls_modal_grab_force_clear(&g_modal_grab, &dismissed_grab_wid)) {
            g_modal_grab_conn = NULL;
            dismissed_grab_reason = CA_GRAB_DISMISS_SESSION_RESET;
        }
        memset(&g_ptr_transitions, 0, sizeof(g_ptr_transitions));
        for (int i = 0; i < MAX_WIN; i++) {
            if (!g_wins[i].used || g_wins[i].level >= CA_SHIELDING_WINDOW_LEVEL)
                continue;
            if (g_wins[i].onscreen && g_wins[i].surface != NULL) {
                mark_win_dirty_locked(&g_wins[i]);
                dirty = 1;
            }
            if (g_wins[i].surface != NULL) {
                to_rel[nrel++] = g_wins[i].surface;
                g_wins[i].surface = NULL;
            }
            if (g_wins[i].prev_surface != NULL) {
                to_rel[nrel++] = g_wins[i].prev_surface;
                g_wins[i].prev_surface = NULL;
            }
            if (g_wins[i].port != MACH_PORT_NULL) {
                mach_port_mod_refs(mach_task_self(), g_wins[i].port, MACH_PORT_RIGHT_RECEIVE, -1);
                g_wins[i].port = MACH_PORT_NULL;
            }
            g_wins[i].used = 0;
            ssurf_clear_window_locked(g_wins[i].wid);
            g_wins[i].onscreen = 0;
            g_wins[i].minimized = 0;
            swept++;
        }
        uint32_t dw = 0, dh = 0;
        ca_render_server_get_display_size(&dw, &dh);
        int32_t mb_h = ca_render_server_get_menubar_height();
        ca_damage_mark_rect(0, 0, (dw > 0) ? (int32_t)dw : (int32_t)CA_DEFAULT_DISP_WIDTH, mb_h);
        dirty = 1;
        wm_recompute_focus_locked();
        g_session_resets++;
        wm_winlist_snapshot_locked(&wl_after);
        int pub_focus = sls_focus_notify_needed_locked();
        int pub_shield = sls_shield_notify_needed_locked();
        pub_winlist = sls_winlist_snapshot_changed(&wl_before, &wl_after);
        pthread_mutex_unlock(&g_wlock);
        if (pub_focus)
            sls_focus_notify_publish();
        if (pub_shield)
            sls_shield_notify_publish();
        if (pub_winlist)
            sls_window_list_notify_publish();
        if (dismissed_grab_wid != 0u)
            sls_modal_grab_notify_dismissed(dismissed_grab_wid, dismissed_grab_reason);
        for (int i = 0; i < nrel; i++)
            release_win_surface(to_rel[i]);
        uint32_t reaped_ctx = ca_render_server_reap_dead_contexts();
        ca_render_server_composite_dirty(&rep.present_seq, &rep.frame_crc, NULL, NULL);
        fprintf(stderr,
                "W7SKY session-reset swept_wins=%u released_surfs=%d reaped_ctx=%u resets=%u\n",
                swept, nrel, reaped_ctx, g_session_resets);
        send_win_reply(reply_port, CA_MSG_WIN_WM_ACTION, &rep);
        return;
    }
    case CA_WM_ACT_GRAB_BEGIN: {
        if (s == NULL || s->conn == NULL || s->conn->dead || s->closed_by_wm || s->minimized) {
            rep.status = 1000;
            break;
        }
        struct sconn *owner = (conn != NULL) ? conn : s->conn;
        if (s->conn != owner || owner->dead) {
            rep.status = 1002;
            break;
        }
        int shield_active = (wm_active_shield_locked() != NULL) ? 1 : 0;
        struct sconn *prev_owner = g_modal_grab_conn;
        uint32_t replaced_wid = 0u;
        int rc = sls_modal_grab_acquire(&g_modal_grab, s->wid, (uint64_t)(uintptr_t)owner,
                                        (uint32_t)req->w, shield_active, &replaced_wid);
        if (rc == -2) {
            g_shield_blocked_events++;
            rep.status = 1002;
            break;
        }
        if (rc != 0) {
            rep.status = 1000;
            break;
        }
        g_modal_grab_conn = owner;
        g_drag_wid = 0;
        g_resize_wid = 0;
        g_ctl_wid = 0;
        wm_clear_grab_locked();
        if (g_hover_traffic_wid != 0 || g_pressed_traffic_wid != 0) {
            int tb_h = ca_render_server_get_titlebar_height();
            int smul = (tb_h > CA_TITLEBAR_HEIGHT) ? 2 : 1;
            if (g_hover_traffic_wid != 0)
                mark_win_controls_dirty_locked(swin_find(g_hover_traffic_wid), tb_h, smul);
            if (g_pressed_traffic_wid != 0 && g_pressed_traffic_wid != g_hover_traffic_wid)
                mark_win_controls_dirty_locked(swin_find(g_pressed_traffic_wid), tb_h, smul);
            g_hover_traffic_wid = 0;
            g_hover_traffic_part = 0;
            g_pressed_traffic_wid = 0;
            g_pressed_traffic_part = 0;
            dirty = 1;
        }
        if (replaced_wid != 0u) {
            dismissed_grab_wid = replaced_wid;
            dismissed_grab_reason = CA_GRAB_DISMISS_REPLACED;
            if (prev_owner != NULL && prev_owner != owner && !prev_owner->dead) {
                prev_owner->refcnt++;
                dismiss_wake_conn = prev_owner;
            }
        }
        break;
    }
    case CA_WM_ACT_GRAB_END: {
        struct sconn *owner = conn;
        if (owner == NULL && s != NULL)
            owner = s->conn;
        int rel = sls_modal_grab_release(&g_modal_grab, req->wid, (uint64_t)(uintptr_t)owner);
        if (rel < 0) {
            rep.status = 1002;
        } else if (rel > 0) {
            g_modal_grab_conn = NULL;
        }
        break;
    }
    default:
        rep.status = -1;
        break;
    }
    if (old_fwid != g_focused_wid) {
        mark_focus_transition_locked(old_fwid, g_focused_wid);
        dirty = 1;
    }
    if (s != NULL) {
        rep.width = (uint32_t)s->w;
        rep.height = (uint32_t)s->h;
    }
    wm_winlist_snapshot_locked(&wl_after);
    pub_winlist = sls_winlist_snapshot_changed(&wl_before, &wl_after) || pub_winlist_force;
    int pub_focus = sls_focus_notify_needed_locked();
    int pub_shield = sls_shield_notify_needed_locked();
    pthread_mutex_unlock(&g_wlock);
    if (pub_focus)
        sls_focus_notify_publish();
    if (pub_shield)
        sls_shield_notify_publish();
    if (pub_winlist)
        sls_window_list_notify_publish();
    if (pub_menubar)
        sls_menubar_state_notify_publish();
    if (dismissed_grab_wid != 0u)
        sls_modal_grab_notify_dismissed(dismissed_grab_wid, dismissed_grab_reason);
    if (dismiss_wake_conn != NULL) {
        deliver_event_target(dismiss_wake_conn);
        sconn_release(dismiss_wake_conn);
    }
    if (drop_prev != NULL)
        release_win_surface(drop_prev);

    if (dirty)
        ca_damage_notify();
    ca_render_server_get_fast_present_info(&rep.present_seq, &rep.frame_crc, NULL, NULL);
    if (wake_conn != NULL)
        deliver_event_target(wake_conn);
    send_win_reply(reply_port, CA_MSG_WIN_WM_ACTION, &rep);
}

static void handle_wm_query(mach_port_t reply_port, mach_msg_header_t *h) {
    ca_msg_wm_query_req_t *req = (ca_msg_wm_query_req_t *)h;
    ca_msg_wm_query_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
    rep.header.msgh_size = sizeof(rep);
    rep.header.msgh_remote_port = reply_port;
    rep.header.msgh_id = CA_MSG_WM_QUERY + 100;

    ca_render_server_get_display_metrics(&rep.present_seq, &rep.disp_width, &rep.disp_height,
                                         &rep.backing_scale);

    pthread_mutex_lock(&g_wlock);
    struct swin *s = req->wid ? swin_find(req->wid) : NULL;
    if (req->wid != 0 && s == NULL) {
        rep.status = 1000;
    } else {
        rep.status = 0;
        if (s != NULL) {
            rep.wid = s->wid;
            rep.x = s->x;
            rep.y = s->y;
            rep.w = s->w;
            rep.h = s->h;
            rep.onscreen = (uint32_t)s->onscreen;
            rep.titled = (uint32_t)s->titled;
            rep.focused = (s->wid == g_focused_wid) ? 1u : 0u;
            rep.minimized = (uint32_t)s->minimized;
            rep.zoomed = (uint32_t)s->zoomed;
            rep.closed_by_wm = (uint32_t)s->closed_by_wm;
            rep.live_resizing = (uint32_t)s->live_resizing;
            rep.resize_seq = s->resize_seq;
            rep.z_order = s->z_order;
        }
        rep.focused_wid = g_focused_wid;
        rep.switcher_active = (uint32_t)g_switcher.active;
        rep.switcher_count = (uint32_t)g_switcher.count;
        rep.switcher_selected = (uint32_t)g_switcher.selected;
        if (g_switcher.active && g_switcher.selected >= 0 &&
            g_switcher.selected < g_switcher.count) {
            strncpy(rep.switcher_selected_app, g_switcher_apps[g_switcher.selected],
                    CA_TITLE_MAX - 1);
        }
        struct swin *fw = g_focused_wid ? swin_find(g_focused_wid) : NULL;
        if (fw != NULL && fw->onscreen) {
            if (fw->title[0] != '\0')
                strncpy(rep.active_title, fw->title, CA_TITLE_MAX - 1);
            if (fw->conn != NULL) {
                rep.active_pid = (int32_t)fw->conn->pid;
                if (fw->conn->app_name[0] != '\0')
                    strncpy(rep.active_app, fw->conn->app_name, CA_TITLE_MAX - 1);
                else if (fw->title[0] != '\0')
                    strncpy(rep.active_app, fw->title, CA_TITLE_MAX - 1);
                if (fw->conn->menu_items[0] != '\0')
                    strncpy(rep.active_menu, fw->conn->menu_items, CA_MENU_ITEMS_MAX - 1);
            }
        } else {
            strncpy(rep.active_app, "EdenOS", CA_TITLE_MAX - 1);
            strncpy(rep.active_title, "Desktop", CA_TITLE_MAX - 1);
        }
        for (int i = 0; i < MAX_WIN; i++) {
            if (g_wins[i].used) {
                rep.active_windows++;
                if (g_wins[i].surface != NULL)
                    rep.active_surfaces++;
            }
        }
    }
    pthread_mutex_unlock(&g_wlock);

    (void)ca_send_mach_reply(&rep.header, sizeof(rep), "W6SKY");
}

/* Phase 8 P8-DSK-1: Cross-Process Drag-and-Drop IPC handlers */
static void handle_drag_register_port(mach_port_t reply_port, mach_msg_header_t *h,
                                      struct sconn *conn) {
    ca_msg_drag_register_port_req_t *req = (ca_msg_drag_register_port_req_t *)h;
    ca_msg_win_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    if (conn == NULL || !(h->msgh_bits & MACH_MSGH_BITS_COMPLEX) ||
        req->body.msgh_descriptor_count < 1 || req->drag_port.type != MACH_MSG_PORT_DESCRIPTOR ||
        req->drag_port.name == MACH_PORT_NULL) {
        rep.status = 1001;
        send_win_reply(reply_port, CA_MSG_DRAG_REGISTER_PORT, &rep);
        return;
    }

    mach_port_t new_port = req->drag_port.name;
    /* Take our own send ref because serve_thread calls cleanup_descriptors(h)
     * right after dispatch() returns. */
    if (mach_port_mod_refs(mach_task_self(), new_port, MACH_PORT_RIGHT_SEND, +1) != KERN_SUCCESS) {
        rep.status = 1001;
        send_win_reply(reply_port, CA_MSG_DRAG_REGISTER_PORT, &rep);
        return;
    }

    mach_port_t old_port = MACH_PORT_NULL;
    pthread_mutex_lock(&g_wlock);
    old_port = conn->drag_port;
    conn->drag_port = new_port;
    pthread_mutex_unlock(&g_wlock);

    if (old_port != MACH_PORT_NULL)
        mach_port_deallocate(mach_task_self(), old_port);

    rep.status = 0;
    send_win_reply(reply_port, CA_MSG_DRAG_REGISTER_PORT, &rep);
}

static void handle_win_set_accepts_drag(mach_port_t reply_port, mach_msg_header_t *h) {
    ca_msg_win_set_accepts_drag_req_t *req = (ca_msg_win_set_accepts_drag_req_t *)h;
    ca_msg_win_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(req->wid);
    if (s != NULL) {
        s->accepts_drag = req->accepts ? 1 : 0;
        rep.status = 0;
    } else {
        rep.status = 1000;
    }
    pthread_mutex_unlock(&g_wlock);
    send_win_reply(reply_port, CA_MSG_WIN_SET_ACCEPTS_DRAG, &rep);
}

static void handle_win_set_size_limits(mach_port_t reply_port, mach_msg_header_t *h) {
    ca_msg_win_set_size_limits_req_t *req = (ca_msg_win_set_size_limits_req_t *)h;
    ca_msg_win_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    if (h->msgh_size < sizeof(ca_msg_win_set_size_limits_req_t)) {
        rep.status = -1;
        send_win_reply(reply_port, CA_MSG_WIN_SET_SIZE_LIMITS, &rep);
        return;
    }
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(req->wid);
    if (s != NULL) {
        s->min_w = (req->min_w > 0) ? req->min_w : 0;
        s->min_h = (req->min_h > 0) ? req->min_h : 0;
        s->max_w = (req->max_w > 0) ? req->max_w : 0;
        s->max_h = (req->max_h > 0) ? req->max_h : 0;
        rep.status = 0;
    } else {
        rep.status = 1000;
    }
    pthread_mutex_unlock(&g_wlock);
    send_win_reply(reply_port, CA_MSG_WIN_SET_SIZE_LIMITS, &rep);
}

static void handle_win_set_input_rect(mach_port_t reply_port, mach_msg_header_t *h) {
    ca_msg_win_set_input_rect_req_t *req = (ca_msg_win_set_input_rect_req_t *)h;
    ca_msg_win_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    if (h->msgh_size < sizeof(ca_msg_win_set_input_rect_req_t)) {
        rep.status = -1;
        send_win_reply(reply_port, CA_MSG_WIN_SET_INPUT_RECT, &rep);
        return;
    }
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(req->wid);
    if (s != NULL) {
        if (req->enabled != 0u && req->w > 0 && req->h > 0) {
            s->has_input_rect = 1;
            s->input_x = req->x;
            s->input_y = req->y;
            s->input_w = req->w;
            s->input_h = req->h;
        } else {
            s->has_input_rect = 0;
            s->input_x = 0;
            s->input_y = 0;
            s->input_w = 0;
            s->input_h = 0;
        }
        rep.status = 0;
    } else {
        rep.status = 1000;
    }
    pthread_mutex_unlock(&g_wlock);
    send_win_reply(reply_port, CA_MSG_WIN_SET_INPUT_RECT, &rep);
}

static void handle_app_policy_query(mach_port_t reply_port, mach_msg_header_t *h) {
    ca_msg_app_policy_req_t *req = (ca_msg_app_policy_req_t *)h;
    ca_msg_app_policy_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
    rep.header.msgh_size = sizeof(rep);
    rep.header.msgh_remote_port = reply_port;
    rep.header.msgh_id = CA_MSG_APP_POLICY_QUERY + 100;
    rep.status = 0;
    rep.policy = -1;
    pthread_mutex_lock(&g_wlock);
    for (struct sconn *c = g_conns; c != NULL; c = c->next) {
        if (!c->dead && c->pid == (pid_t)req->pid) {
            rep.policy = c->activation_policy;
            break;
        }
    }
    pthread_mutex_unlock(&g_wlock);
    (void)ca_send_mach_reply(&rep.header, sizeof(rep), "W6SKY");
}

static void handle_drag_begin(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    ca_msg_drag_begin_req_t *req = (ca_msg_drag_begin_req_t *)h;
    ca_msg_drag_begin_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
    rep.header.msgh_size = sizeof(rep);
    rep.header.msgh_remote_port = reply_port;
    rep.header.msgh_id = CA_MSG_DRAG_BEGIN + 100;

    if (conn == NULL) {
        rep.status = 1001;
        (void)ca_send_mach_reply(&rep.header, sizeof(rep), "W6SKY");
        return;
    }

    IOSurfaceRef surf = NULL;
    if ((h->msgh_bits & MACH_MSGH_BITS_COMPLEX) && req->body.msgh_descriptor_count >= 1 &&
        req->surface_port.type == MACH_MSG_PORT_DESCRIPTOR &&
        req->surface_port.name != MACH_PORT_NULL) {
        surf = IOSurfaceLookupFromMachPort(req->surface_port.name);
        mach_port_deallocate(mach_task_self(), req->surface_port.name);
    }

    dnd_pending_ev_t evs[4];
    int nevs = 0;
    IOSurfaceRef old_surf = NULL;

    pthread_mutex_lock(&g_wlock);
    if (g_dnd.active) {
        old_surf = dnd_finish_locked(0, 0, 1, evs, &nevs, 4);
    }
    g_dnd.active = 1;
    g_dnd.session_id = g_next_drag_session_id++;
    g_dnd.source_wid = req->source_wid;
    g_dnd.source_conn = conn;
    g_dnd.target_wid = 0;
    g_dnd.target_conn = NULL;
    g_dnd.allowed_ops = req->allowed_ops ? req->allowed_ops : 1u;
    g_dnd.accepted_op = 0;
    g_dnd.x = req->x;
    g_dnd.y = req->y;
    g_dnd.img_w = req->img_w > 0 ? req->img_w : 48;
    g_dnd.img_h = req->img_h > 0 ? req->img_h : 48;
    g_dnd.hot_x = req->hot_x;
    g_dnd.hot_y = req->hot_y;
    g_dnd.overlay_surface = surf;
    strncpy(g_dnd.pboard_name, req->pboard_name, CA_DRAG_PBOARD_MAX - 1);
    g_dnd.pboard_name[CA_DRAG_PBOARD_MAX - 1] = '\0';
    dnd_update_position_locked(req->x, req->y, evs, &nevs, 4);
    rep.status = 0;
    rep.session_id = g_dnd.session_id;
    pthread_mutex_unlock(&g_wlock);

    if (old_surf != NULL)
        release_win_surface(old_surf);
    dnd_flush_events(evs, nevs);
    ca_damage_notify();

    (void)ca_send_mach_reply(&rep.header, sizeof(rep), "W6SKY");
}

static void handle_drag_move(mach_port_t reply_port, mach_msg_header_t *h) {
    ca_msg_drag_move_req_t *req = (ca_msg_drag_move_req_t *)h;
    ca_msg_win_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    dnd_pending_ev_t evs[4];
    int nevs = 0;
    int dirty = 0;

    pthread_mutex_lock(&g_wlock);
    if (g_dnd.active && (req->session_id == 0 || req->session_id == g_dnd.session_id)) {
        dirty = dnd_update_position_locked(req->x, req->y, evs, &nevs, 4);
        rep.status = 0;
    } else {
        rep.status = 1000;
    }
    pthread_mutex_unlock(&g_wlock);

    dnd_flush_events(evs, nevs);
    if (dirty)
        ca_damage_notify();
    send_win_reply(reply_port, CA_MSG_DRAG_MOVE, &rep);
}

static void handle_drag_drop(mach_port_t reply_port, mach_msg_header_t *h) {
    ca_msg_drag_move_req_t *req = (ca_msg_drag_move_req_t *)h;
    ca_msg_win_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    dnd_pending_ev_t evs[4];
    int nevs = 0;
    IOSurfaceRef rel = NULL;
    int dirty = 0;

    pthread_mutex_lock(&g_wlock);
    if (g_dnd.active && (req->session_id == 0 || req->session_id == g_dnd.session_id)) {
        dirty = dnd_update_position_locked(req->x, req->y, evs, &nevs, 4);
        if (g_dnd.target_wid != 0 && g_dnd.target_conn != NULL) {
            dnd_queue_event_locked(evs, &nevs, 4, g_dnd.target_conn, SLS_EVT_DRAG_DROP,
                                   g_dnd.target_wid, g_dnd.x, g_dnd.y, g_dnd.allowed_ops,
                                   g_dnd.accepted_op, 1);
        } else {
            rel = dnd_finish_locked(0, 0, 0, evs, &nevs, 4);
            dirty = 1;
        }
        rep.status = 0;
    } else {
        rep.status = 1000;
    }
    pthread_mutex_unlock(&g_wlock);

    if (rel != NULL)
        release_win_surface(rel);
    dnd_flush_events(evs, nevs);
    if (dirty)
        ca_damage_notify();
    send_win_reply(reply_port, CA_MSG_DRAG_DROP, &rep);
}

static void handle_drag_reply(mach_port_t reply_port, mach_msg_header_t *h) {
    ca_msg_drag_reply_req_t *req = (ca_msg_drag_reply_req_t *)h;
    ca_msg_win_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    dnd_pending_ev_t evs[2];
    int nevs = 0;
    int dirty = 0;

    pthread_mutex_lock(&g_wlock);
    if (g_dnd.active && (req->session_id == 0 || req->session_id == g_dnd.session_id)) {
        if (req->target_wid == 0 || req->target_wid == g_dnd.target_wid) {
            g_dnd.accepted_op = req->accepted_op & g_dnd.allowed_ops;
            dnd_mark_overlay_dirty_locked();
            dirty = 1;
            if (g_dnd.source_conn != NULL) {
                dnd_queue_event_locked(evs, &nevs, 2, g_dnd.source_conn, SLS_EVT_DRAG_FEEDBACK,
                                       g_dnd.source_wid, g_dnd.x, g_dnd.y, g_dnd.allowed_ops,
                                       g_dnd.accepted_op, g_dnd.accepted_op ? 1u : 0u);
            }
        }
        rep.status = 0;
    } else {
        rep.status = 1000;
    }
    pthread_mutex_unlock(&g_wlock);

    dnd_flush_events(evs, nevs);
    if (dirty)
        ca_damage_notify();
    send_win_reply(reply_port, CA_MSG_DRAG_REPLY, &rep);
}

static void handle_drag_drop_result(mach_port_t reply_port, mach_msg_header_t *h) {
    ca_msg_drag_drop_result_req_t *req = (ca_msg_drag_drop_result_req_t *)h;
    ca_msg_win_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    dnd_pending_ev_t evs[2];
    int nevs = 0;
    IOSurfaceRef rel = NULL;

    pthread_mutex_lock(&g_wlock);
    if (g_dnd.active && (req->session_id == 0 || req->session_id == g_dnd.session_id)) {
        uint32_t op =
            req->accepted ? (req->performed_op ? req->performed_op : g_dnd.accepted_op) : 0u;
        rel = dnd_finish_locked(req->accepted ? 1u : 0u, op, 0, evs, &nevs, 2);
        rep.status = 0;
    } else {
        rep.status = 1000;
    }
    pthread_mutex_unlock(&g_wlock);

    if (rel != NULL)
        release_win_surface(rel);
    dnd_flush_events(evs, nevs);
    ca_damage_notify();
    send_win_reply(reply_port, CA_MSG_DRAG_DROP_RESULT, &rep);
}

static void handle_drag_cancel(mach_port_t reply_port, mach_msg_header_t *h) {
    ca_msg_drag_cancel_req_t *req = (ca_msg_drag_cancel_req_t *)h;
    ca_msg_win_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    dnd_pending_ev_t evs[4];
    int nevs = 0;
    IOSurfaceRef rel = NULL;

    pthread_mutex_lock(&g_wlock);
    if (g_dnd.active && (req->session_id == 0 || req->session_id == g_dnd.session_id)) {
        rel = dnd_finish_locked(0, 0, 1, evs, &nevs, 4);
        rep.status = 0;
    } else {
        rep.status = 0;
    }
    pthread_mutex_unlock(&g_wlock);

    if (rel != NULL)
        release_win_surface(rel);
    dnd_flush_events(evs, nevs);
    ca_damage_notify();
    send_win_reply(reply_port, CA_MSG_DRAG_CANCEL, &rep);
}

static void handle_drag_query(mach_port_t reply_port, mach_msg_header_t *h) {
    (void)h;
    ca_msg_drag_query_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
    rep.header.msgh_size = sizeof(rep);
    rep.header.msgh_remote_port = reply_port;
    rep.header.msgh_id = CA_MSG_DRAG_QUERY + 100;

    pthread_mutex_lock(&g_wlock);
    rep.status = 0;
    rep.active = (uint32_t)g_dnd.active;
    rep.session_id = g_dnd.session_id;
    rep.source_wid = g_dnd.source_wid;
    rep.target_wid = g_dnd.target_wid;
    rep.x = g_dnd.x;
    rep.y = g_dnd.y;
    rep.allowed_ops = g_dnd.allowed_ops;
    rep.accepted_op = g_dnd.accepted_op;
    rep.overlay_w = g_dnd.img_w;
    rep.overlay_h = g_dnd.img_h;
    rep.events_sent = g_dnd.events_sent;
    strncpy(rep.pboard_name, g_dnd.pboard_name, CA_DRAG_PBOARD_MAX - 1);
    rep.pboard_name[CA_DRAG_PBOARD_MAX - 1] = '\0';
    pthread_mutex_unlock(&g_wlock);

    (void)ca_send_mach_reply(&rep.header, sizeof(rep), "W6SKY");
}

static void *cleanup_thread_main(void *arg) {
    struct cleanup_arg *a = arg;
    unsigned char *buf = malloc(RECV_BUFSZ);
    if (buf != NULL) {
        mach_msg_header_t *h = (mach_msg_header_t *)buf;
        memset(buf, 0, RECV_BUFSZ);
        mach_msg(h, MACH_RCV_MSG, 0, RECV_BUFSZ, a->notify, MACH_PORT_NULL, MACH_PORT_NULL);
        free(buf);
    }
    int64_t t0_ns = sky_mono_ns();
    IOSurfaceRef to_release[MAX_WIN * 2 + 2];
    int nrel = 0;
    int dirty = 0;
    uint32_t rem_wins = 0, rem_surfs = 0;
    pthread_mutex_lock(&g_wlock);
    sls_winlist_snapshot_t wl_before, wl_after;
    wm_winlist_snapshot_locked(&wl_before);
    uint32_t old_fwid = g_focused_wid;
    int freed = 0;
    for (int i = 0; i < MAX_WIN; i++) {
        if (g_wins[i].used && g_wins[i].conn == a->conn) {
            if (g_wins[i].onscreen && g_wins[i].surface != NULL) {
                mark_win_dirty_locked(&g_wins[i]);
                dirty = 1;
            }
            if (g_wins[i].surface != NULL) {
                to_release[nrel++] = g_wins[i].surface;
                g_wins[i].surface = NULL;
            }
            if (g_wins[i].prev_surface != NULL) {
                to_release[nrel++] = g_wins[i].prev_surface;
                g_wins[i].prev_surface = NULL;
            }
            if (g_min_anim_active && g_min_anim_wid == g_wins[i].wid) {
                int ax, ay, aw, ah;
                min_anim_rect_at(g_min_progress, &ax, &ay, &aw, &ah);
                ca_damage_mark_rect(ax - 4, ay - 4, ax + aw + 4, ay + ah + 4);
                g_min_anim_active = 0;
                g_min_anim_wid = 0;
                g_min_anim_reverse = 0;
                if (g_min_anim_surface != NULL) {
                    to_release[nrel++] = g_min_anim_surface;
                    g_min_anim_surface = NULL;
                }
                dirty = 1;
            }
            if (g_wins[i].port != MACH_PORT_NULL)
                mach_port_mod_refs(mach_task_self(), g_wins[i].port, MACH_PORT_RIGHT_RECEIVE, -1);
            wm_clear_window_pointer_state_locked(g_wins[i].wid);
            if (g_focused_wid == g_wins[i].wid)
                g_focused_wid = 0;
            if (g_key_wid == g_wins[i].wid)
                g_key_wid = 0;
            g_wins[i].port = MACH_PORT_NULL;
            g_wins[i].used = 0;
            ssurf_clear_window_locked(g_wins[i].wid);
            freed++;
        }
    }
    if (g_grab_conn == a->conn)
        wm_clear_grab_locked();
    uint32_t dismissed_grab_wid = 0u;
    if (sls_modal_grab_on_owner_exit(&g_modal_grab, (uint64_t)(uintptr_t)a->conn,
                                     &dismissed_grab_wid)) {
        g_modal_grab_conn = NULL;
    }
    if (g_switcher.active) {
        g_switcher.active = 0;
        g_switcher.suppress_tab_up = 0;
        g_switcher.suppress_esc_up = 0;
        wm_mark_switcher_dirty_locked();
        dirty = 1;
    }
    wm_recompute_focus_locked();
    if (old_fwid != g_focused_wid) {
        mark_focus_transition_locked(old_fwid, g_focused_wid);
        dirty = 1;
    }
    for (int i = 0; i < MAX_WIN; i++) {
        if (g_wins[i].used) {
            rem_wins++;
            if (g_wins[i].surface != NULL)
                rem_surfs++;
        }
    }
    a->conn->dead = 1;
    int pointer_assoc_changed = 0;
    if (g_pointer_disassoc_conn == a->conn) {
        pointer_assoc_changed = sls_pointer_reassociate_locked();
    }
    if (pointer_assoc_changed)
        sls_input_publish_locked();
    int cursor_hw_update = 0;
    int32_t cursor_hw_x = 0, cursor_hw_y = 0, cursor_hw_hx = 0, cursor_hw_hy = 0;
    int cursor_hw_vis = 1;
    int hide_left = a->conn->cursor_hide_count;
    if (hide_left > g_cursor_hide_count)
        hide_left = g_cursor_hide_count;
    if (hide_left > 0)
        g_cursor_hide_count -= hide_left;
    a->conn->cursor_hide_count = 0;
    a->conn->cursor_obscured = 0;
    if (cursor_visibility_recompute_locked()) {
        if (ca_render_server_hw_cursor_available()) {
            cursor_hw_update = 1;
            cursor_hw_x = g_cursor_x;
            cursor_hw_y = g_cursor_y;
            cursor_hw_hx = g_cursor_hx;
            cursor_hw_hy = g_cursor_hy;
            cursor_hw_vis = g_cursor_visible;
        } else {
            mark_cursor_dirty(g_cursor_x, g_cursor_y);
            dirty = 1;
        }
    }
    sl_cursor_registry_owner_cleanup(&g_cursor_reg, a->conn->owner_id);
    sl_transition_owner_cleanup(&g_transitions, a->conn->owner_id);
    sl_tap_owner_cleanup(&g_taps, a->conn->owner_id);
    sl_hotkey_owner_cleanup(&g_hotkeys, a->conn->owner_id);
    sl_space_owner_cleanup(&g_spaces, a->conn->owner_id);
    kf_remove_conn_locked(a->conn->owner_id, 0);
    for (struct sconn **pp = &g_conns; *pp != NULL; pp = &(*pp)->next) {
        if (*pp == a->conn) {
            *pp = a->conn->next;
            break;
        }
    }
    for (int i = 0; i < 2; i++) {
        if (a->conn->client[i] != MACH_PORT_NULL) {
            /* mach_port_deallocate cleanly frees both SEND and DEAD_NAME rights */
            mach_port_deallocate(mach_task_self(), a->conn->client[i]);
            a->conn->client[i] = MACH_PORT_NULL;
        }
    }
    if (a->conn->drag_port != MACH_PORT_NULL) {
        mach_port_deallocate(mach_task_self(), a->conn->drag_port);
        a->conn->drag_port = MACH_PORT_NULL;
    }
    dnd_pending_ev_t dnd_evs[2];
    int dnd_nevs = 0;
    if (g_dnd.active && g_dnd.source_conn == a->conn) {
        IOSurfaceRef ds = dnd_finish_locked(0, 0, 1, dnd_evs, &dnd_nevs, 2);
        if (ds != NULL)
            to_release[nrel++] = ds;
        dirty = 1;
    } else if (g_dnd.active && g_dnd.target_conn == a->conn) {
        g_dnd.target_wid = 0;
        g_dnd.target_conn = NULL;
        g_dnd.accepted_op = 0;
    }
    wm_winlist_snapshot_locked(&wl_after);
    int pub_focus = sls_focus_notify_needed_locked();
    int pub_shield = sls_shield_notify_needed_locked();
    int pub_winlist = sls_winlist_snapshot_changed(&wl_before, &wl_after);
    pthread_mutex_unlock(&g_wlock);
    if (pub_focus)
        sls_focus_notify_publish();
    if (pub_shield)
        sls_shield_notify_publish();
    if (pub_winlist)
        sls_window_list_notify_publish();
    if (dismissed_grab_wid != 0u)
        sls_modal_grab_notify_dismissed(dismissed_grab_wid, CA_GRAB_DISMISS_OWNER_EXIT);
    dnd_flush_events(dnd_evs, dnd_nevs);
    for (int i = 0; i < 2; i++) {
        if (a->conn->port[i] != MACH_PORT_NULL) {
            mach_port_mod_refs(mach_task_self(), a->conn->port[i], MACH_PORT_RIGHT_RECEIVE, -1);
            a->conn->port[i] = MACH_PORT_NULL;
        }
    }
    for (int i = 0; i < nrel; i++)
        release_win_surface(to_release[i]);
    uint32_t reaped_ctx = ca_render_server_reap_dead_contexts();
    if (cursor_hw_update)
        ca_render_server_hw_cursor_update(cursor_hw_x, cursor_hw_y, cursor_hw_hx, cursor_hw_hy,
                                          cursor_hw_vis);
    if (dirty || reaped_ctx > 0)
        ca_damage_notify();
    uint64_t teardown_us = (uint64_t)((sky_mono_ns() - t0_ns) / 1000LL);
    ca_render_server_record_teardown_us(teardown_us);
    fprintf(stderr,
            "W6SKY connection cleanup windows=%d surfaces=%d contexts=%u remaining_wins=%u "
            "remaining_surfs=%u teardown_us=%llu\n",
            freed, nrel, reaped_ctx, rem_wins, rem_surfs, (unsigned long long)teardown_us);
    fflush(stderr);
    mach_port_mod_refs(mach_task_self(), a->notify, MACH_PORT_RIGHT_SEND, -1);
    mach_port_mod_refs(mach_task_self(), a->notify, MACH_PORT_RIGHT_RECEIVE, -1);
    sconn_release(a->conn);
    free(a);
    return NULL;
}

/* ---- W7: input events to the connection event ports ----
 * W2's hidd forwards IOHID events to clients of com.apple.iohideventsystem.
 * The full host event record is not known yet (Docs/arm64/W7.md: the only
 * observed host delivery to the event port is a 24-byte header-only message,
 * id 0), so the server sends exactly that observed wakeup to the client's
 * first 40202 port (the one SLSGetEventPort returns). */
static IOHIDEventSystemClientRef g_hid_client = NULL;
static uint64_t g_tablet_senders[16];
static int g_tablet_sender_count = 0;
static uint64_t g_mouse_senders[16];
static int g_mouse_sender_count = 0;

static int sender_in_list(const uint64_t *list, int count, uint64_t sid) {
    for (int i = 0; i < count; i++) {
        if (list[i] == sid)
            return 1;
    }
    return 0;
}

static struct {
    uint64_t sid;
    uint32_t btn;
    uint64_t keys[2];
    int used;
} g_sender_btns[16];

/* USB HID keyboard usage (page 0x07) -> macOS virtual keycode (kVK/ADB).
 * Same layout values AppKit's HID bridge uses for NSEvent keyCode. */
static int sls_hid_usage_to_kvk(uint32_t usage) {
    if (usage >= 0x04u && usage <= 0x1Du) {
        static const uint8_t letter_kc[26] = {0x00, 0x0B, 0x08, 0x02, 0x0E, 0x03, 0x05, 0x04, 0x22,
                                              0x26, 0x28, 0x25, 0x2E, 0x2D, 0x1F, 0x23, 0x0C, 0x0F,
                                              0x01, 0x11, 0x20, 0x09, 0x0D, 0x07, 0x10, 0x06};
        return letter_kc[usage - 0x04u];
    }
    if (usage >= 0x1Eu && usage <= 0x27u) {
        static const uint8_t num_kc[10] = {0x12, 0x13, 0x14, 0x15, 0x17,
                                           0x16, 0x1A, 0x1C, 0x19, 0x1D};
        return num_kc[usage - 0x1Eu];
    }
    if (usage >= 0x3Au && usage <= 0x45u) {
        static const uint8_t fn_kc[12] = {0x7A, 0x78, 0x63, 0x76, 0x60, 0x61,
                                          0x62, 0x64, 0x65, 0x6D, 0x67, 0x6F};
        return fn_kc[usage - 0x3Au];
    }
    switch (usage) {
    case 0x28:
        return 0x24; /* Return */
    case 0x29:
        return 0x35; /* Escape */
    case 0x2A:
        return 0x33; /* Delete/Backspace */
    case 0x2B:
        return 0x30; /* Tab */
    case 0x2C:
        return 0x31; /* Space */
    case 0x2D:
        return 0x1B; /* - _ */
    case 0x2E:
        return 0x18; /* = + */
    case 0x2F:
        return 0x21; /* [ { */
    case 0x30:
        return 0x1E; /* ] } */
    case 0x31:
        return 0x2A; /* \ | */
    case 0x32:
        return 0x2A; /* Non-US # ~ */
    case 0x33:
        return 0x29; /* ; : */
    case 0x34:
        return 0x27; /* ' " */
    case 0x35:
        return 0x32; /* ` ~ */
    case 0x36:
        return 0x2B; /* , < */
    case 0x37:
        return 0x2F; /* . > */
    case 0x38:
        return 0x2C; /* / ? */
    case 0x39:
        return 0x39; /* Caps Lock */
    case 0x46:
        return 0x69; /* Print Screen */
    case 0x47:
        return 0x6B; /* Scroll Lock */
    case 0x48:
        return 0x71; /* Pause */
    case 0x49:
        return 0x72; /* Insert/Help */
    case 0x4A:
        return 0x73; /* Home */
    case 0x4B:
        return 0x74; /* Page Up */
    case 0x4C:
        return 0x75; /* Forward Delete */
    case 0x4D:
        return 0x77; /* End */
    case 0x4E:
        return 0x79; /* Page Down */
    case 0x4F:
        return 0x7C; /* Right Arrow */
    case 0x50:
        return 0x7B; /* Left Arrow */
    case 0x51:
        return 0x7D; /* Down Arrow */
    case 0x52:
        return 0x7E; /* Up Arrow */
    case 0x53:
        return 0x47; /* Keypad Clear/Num Lock */
    case 0x54:
        return 0x4B; /* Keypad / */
    case 0x55:
        return 0x43; /* Keypad * */
    case 0x56:
        return 0x4E; /* Keypad - */
    case 0x57:
        return 0x45; /* Keypad + */
    case 0x58:
        return 0x4C; /* Keypad Enter */
    case 0x59:
        return 0x53; /* Keypad 1 */
    case 0x5A:
        return 0x54; /* Keypad 2 */
    case 0x5B:
        return 0x55; /* Keypad 3 */
    case 0x5C:
        return 0x56; /* Keypad 4 */
    case 0x5D:
        return 0x57; /* Keypad 5 */
    case 0x5E:
        return 0x58; /* Keypad 6 */
    case 0x5F:
        return 0x59; /* Keypad 7 */
    case 0x60:
        return 0x5B; /* Keypad 8 */
    case 0x61:
        return 0x5C; /* Keypad 9 */
    case 0x62:
        return 0x52; /* Keypad 0 */
    case 0x63:
        return 0x41; /* Keypad . */
    case 0x64:
        return 0x0A; /* ISO Section */
    case 0x65:
        return 0x6E; /* Application/Menu */
    case 0x66:
        return 0x7F; /* Power */
    case 0x67:
        return 0x51; /* Keypad = */
    case 0x68:
        return 0x69; /* F13 */
    case 0x69:
        return 0x6B; /* F14 */
    case 0x6A:
        return 0x71; /* F15 */
    case 0x6B:
        return 0x6A; /* F16 */
    case 0x6C:
        return 0x40; /* F17 */
    case 0x6D:
        return 0x4F; /* F18 */
    case 0x6E:
        return 0x50; /* F19 */
    case 0x6F:
        return 0x5A; /* F20 */
    case 0x75:
        return 0x72; /* Help */
    case 0x7F:
        return 0x4A; /* Mute */
    case 0x80:
        return 0x48; /* Volume Up */
    case 0x81:
        return 0x49; /* Volume Down */
    case 0xE0:
        return 0x3B; /* Left Control */
    case 0xE1:
        return 0x38; /* Left Shift */
    case 0xE2:
        return 0x3A; /* Left Option */
    case 0xE3:
        return 0x37; /* Left Command */
    case 0xE4:
        return 0x3E; /* Right Control */
    case 0xE5:
        return 0x3C; /* Right Shift */
    case 0xE6:
        return 0x3D; /* Right Option */
    case 0xE7:
        return 0x36; /* Right Command */
    default:
        return -1;
    }
}

static int sls_keys_has(const uint64_t keys[2], unsigned kvk) {
    if (kvk >= 128u)
        return 0;
    return (int)((keys[kvk >> 6] >> (kvk & 63u)) & 1u);
}

/* Whether the snapshot is hidden from callers other than the shield window
 * owner.  A shield is a window at or above CA_SHIELDING_WINDOW_LEVEL (the lock
 * screen); login before session ready has no shield, so nobody sees input. */
static void sls_input_restriction_locked(uint32_t *restricted, int32_t *owner_pid) {
    struct swin *shield = wm_active_shield_locked();
    uint32_t res = 0;
    int32_t owner = 0;
    if (shield != NULL) {
        res = 1;
        if (shield->conn != NULL && shield->conn->pid > 0)
            owner = (int32_t)shield->conn->pid;
    } else if (!g_session_ready || g_login_mode) {
        res = 1;
    }
    if (restricted != NULL)
        *restricted = res;
    if (owner_pid != NULL)
        *owner_pid = owner;
}

/* Writer side runs only while g_wlock is held (HID event callback, shield
 * changes and disconnect notification); readers spin only during the few
 * stores below. */
static void sls_input_publish_locked(void) {
    uint32_t buttons = 0;
    uint64_t keys[2] = {0, 0};
    for (int i = 0; i < 16; i++) {
        if (!g_sender_btns[i].used)
            continue;
        buttons |= g_sender_btns[i].btn;
        keys[0] |= g_sender_btns[i].keys[0];
        keys[1] |= g_sender_btns[i].keys[1];
    }
    uint64_t flags = 0;
    if (sls_keys_has(keys, 0x38u) || sls_keys_has(keys, 0x3Cu))
        flags |= 0x00020000ULL; /* kCGEventFlagMaskShift */
    if (sls_keys_has(keys, 0x3Bu) || sls_keys_has(keys, 0x3Eu))
        flags |= 0x00040000ULL; /* kCGEventFlagMaskControl */
    if (sls_keys_has(keys, 0x3Au) || sls_keys_has(keys, 0x3Du))
        flags |= 0x00080000ULL; /* kCGEventFlagMaskAlternate */
    if (sls_keys_has(keys, 0x37u) || sls_keys_has(keys, 0x36u))
        flags |= 0x00100000ULL; /* kCGEventFlagMaskCommand */
    uint32_t restricted = 0;
    int32_t owner_pid = 0;
    sls_input_restriction_locked(&restricted, &owner_pid);
    uint32_t seq = __atomic_load_n(&g_input_seq, __ATOMIC_RELAXED);
    __atomic_store_n(&g_input_seq, seq + 1u, __ATOMIC_RELAXED);
    __atomic_thread_fence(__ATOMIC_RELEASE);
    __atomic_store_n(&g_input_buttons, buttons, __ATOMIC_RELAXED);
    __atomic_store_n(&g_input_flags, flags, __ATOMIC_RELAXED);
    __atomic_store_n(&g_input_keys[0], keys[0], __ATOMIC_RELAXED);
    __atomic_store_n(&g_input_keys[1], keys[1], __ATOMIC_RELAXED);
    __atomic_store_n(&g_input_restricted, restricted, __ATOMIC_RELAXED);
    __atomic_store_n(&g_input_owner_pid, owner_pid, __ATOMIC_RELAXED);
    __atomic_store_n(&g_input_cursor_x, g_cursor_x, __ATOMIC_RELAXED);
    __atomic_store_n(&g_input_cursor_y, g_cursor_y, __ATOMIC_RELAXED);
    __atomic_store_n(&g_input_delta_x, g_pointer_delta_x, __ATOMIC_RELAXED);
    __atomic_store_n(&g_input_delta_y, g_pointer_delta_y, __ATOMIC_RELAXED);
    __atomic_store_n(&g_input_pointer_associated, g_pointer_associated, __ATOMIC_RELAXED);
    __atomic_store_n(&g_input_seq, seq + 2u, __ATOMIC_RELEASE);
}

static int sender_slot_locked(uint64_t sid) {
    int free_slot = -1;
    for (int i = 0; i < 16; i++) {
        if (g_sender_btns[i].used && g_sender_btns[i].sid == sid)
            return i;
        if (!g_sender_btns[i].used && free_slot < 0)
            free_slot = i;
    }
    if (free_slot >= 0) {
        memset(&g_sender_btns[free_slot], 0, sizeof(g_sender_btns[free_slot]));
        g_sender_btns[free_slot].used = 1;
        g_sender_btns[free_slot].sid = sid;
    }
    return free_slot;
}

static uint32_t update_combined_buttons_locked(uint64_t sid, uint32_t btn) {
    int slot = sender_slot_locked(sid);
    if (slot >= 0)
        g_sender_btns[slot].btn = btn;
    uint32_t combined = 0;
    for (int i = 0; i < 16; i++) {
        if (g_sender_btns[i].used)
            combined |= g_sender_btns[i].btn;
    }
    sls_input_publish_locked();
    return combined;
}

static void update_key_state_locked(uint64_t sid, uint32_t usage, int down) {
    int kvk = sls_hid_usage_to_kvk(usage);
    if (kvk < 0)
        return;
    int slot = sender_slot_locked(sid);
    if (slot < 0)
        return;
    uint64_t bit = 1ULL << ((unsigned)kvk & 63u);
    if (down)
        g_sender_btns[slot].keys[(unsigned)kvk >> 6] |= bit;
    else
        g_sender_btns[slot].keys[(unsigned)kvk >> 6] &= ~bit;
    sls_input_publish_locked();
}

static void sls_input_remove_sender(uint64_t sid) {
    int changed = 0;
    pthread_mutex_lock(&g_wlock);
    for (int i = 0; i < 16; i++) {
        if (g_sender_btns[i].used && g_sender_btns[i].sid == sid) {
            memset(&g_sender_btns[i], 0, sizeof(g_sender_btns[i]));
            changed = 1;
            break;
        }
    }
    if (changed) {
        uint32_t combined = 0;
        for (int i = 0; i < 16; i++) {
            if (g_sender_btns[i].used)
                combined |= g_sender_btns[i].btn;
        }
        g_cursor_btn = combined;
        sls_input_publish_locked();
    }
    pthread_mutex_unlock(&g_wlock);
}

static void refresh_hid_senders(IOHIDEventSystemClientRef client) {
    if (client == NULL)
        return;
    g_tablet_sender_count = 0;
    g_mouse_sender_count = 0;
    CFArrayRef services = IOHIDEventSystemClientCopyServices(client);
    if (services == NULL)
        return;
    CFIndex n = CFArrayGetCount(services);
    for (CFIndex i = 0; i < n; i++) {
        IOHIDServiceClientRef s = (IOHIDServiceClientRef)CFArrayGetValueAtIndex(services, i);
        if (s == NULL)
            continue;
        CFTypeRef pReg = IOHIDServiceClientCopyProperty(s, CFSTR("RegistryID"));
        CFTypeRef pProd = IOHIDServiceClientCopyProperty(s, CFSTR("Product"));
        CFTypeRef pPage = IOHIDServiceClientCopyProperty(s, CFSTR("DeviceUsagePage"));
        CFTypeRef pUsage = IOHIDServiceClientCopyProperty(s, CFSTR("DeviceUsage"));
        int64_t reg = 0;
        int page = 0, usage = 0;
        char prod[64] = "";
        if (pReg != NULL) {
            CFNumberGetValue(pReg, kCFNumberSInt64Type, &reg);
            CFRelease(pReg);
        }
        if (pProd != NULL) {
            CFStringGetCString(pProd, prod, sizeof(prod), kCFStringEncodingUTF8);
            CFRelease(pProd);
        }
        if (pPage != NULL) {
            CFNumberGetValue(pPage, kCFNumberIntType, &page);
            CFRelease(pPage);
        }
        if (pUsage != NULL) {
            CFNumberGetValue(pUsage, kCFNumberIntType, &usage);
            CFRelease(pUsage);
        }
        if (reg != 0) {
            if ((strstr(prod, "Tablet") != NULL || page == 0x0D || usage == 4 || usage == 5) &&
                g_tablet_sender_count < 16)
                g_tablet_senders[g_tablet_sender_count++] = (uint64_t)reg;
            else if ((strstr(prod, "Mouse") != NULL || strstr(prod, "Touchpad") != NULL ||
                      (page == 0x01 && usage == 2)) &&
                     g_mouse_sender_count < 16)
                g_mouse_senders[g_mouse_sender_count++] = (uint64_t)reg;
        }
    }
    CFRelease(services);
}

static void send_wakeup_locked(struct sconn *c, int *delivered) {
    if (c == NULL || c->dead || c->client[0] == MACH_PORT_NULL)
        return;
    mach_msg_header_t h;
    memset(&h, 0, sizeof(h));
    h.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
    h.msgh_size = sizeof(h);
    h.msgh_remote_port = c->client[0];
    h.msgh_id = 0;
    /* Non-blocking wakeup (0 ms timeout): if the client's wakeup port queue is
     * already full, unread wakeups are already queued. Never stall hid_thread
     * or hold g_wlock waiting on a full client port (e.g. Dock/SystemUIServer/
     * loginwindow), which otherwise adds N*10ms of lag to every mouse move. */
    kern_return_t kr = mach_msg(&h, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(h), 0, MACH_PORT_NULL,
                                0, MACH_PORT_NULL);
    if (kr == KERN_SUCCESS) {
        (*delivered)++;
    } else if (kr == MACH_SEND_INVALID_DEST) {
        mach_port_mod_refs(mach_task_self(), c->client[0], MACH_PORT_RIGHT_SEND, -1);
        c->client[0] = MACH_PORT_NULL;
    }
}

static int g_log_input_events = -1;

static int sky_log_input_events_enabled(void) {
    if (g_log_input_events < 0) {
        const char *v = getenv("EDEN_SKY_LOG_EVENTS");
        g_log_input_events = (v != NULL && v[0] != '\0' && v[0] != '0') ? 1 : 0;
    }
    return g_log_input_events;
}

static int deliver_event_locked(struct sconn *target, int allow_broadcast, int *out_seq) {
    int n = 0;
    g_event_seq++;
    struct swin *shield = wm_active_shield_locked();
    if (shield != NULL) {
        /* Strict Lock-Screen HID Shield: NEVER deliver or broadcast HID wakeups
         * to any connection below kCGShieldingWindowLevel. */
        if (target != NULL && target != shield->conn) {
            g_shield_blocked_events++;
            if (out_seq != NULL)
                *out_seq = g_event_seq;
            return 0;
        }
        if (shield->conn != NULL && !shield->conn->dead &&
            shield->conn->client[0] != MACH_PORT_NULL) {
            send_wakeup_locked(shield->conn, &n);
        }
        if (out_seq != NULL)
            *out_seq = g_event_seq;
        return n;
    }
    if (target != NULL) {
        if (!target->dead && target->client[0] != MACH_PORT_NULL)
            send_wakeup_locked(target, &n);
    } else if (allow_broadcast) {
        for (struct sconn *c = g_conns; c != NULL; c = c->next)
            send_wakeup_locked(c, &n);
    }
    if (out_seq != NULL)
        *out_seq = g_event_seq;
    return n;
}

static int deliver_event_target_locked(struct sconn *target, int *out_seq) {
    return deliver_event_locked(target, target == NULL, out_seq);
}

static void deliver_event_target(struct sconn *target) {
    int seq = 0;
    pthread_mutex_lock(&g_wlock);
    int n = deliver_event_target_locked(target, &seq);
    pthread_mutex_unlock(&g_wlock);
    if (sky_log_input_events_enabled()) {
        fprintf(stderr, "W7SKY event seq=%d delivered=%d\n", seq, n);
        fflush(stderr);
    }
}

/* Hit-test (px, py) against visible windows front-to-back. Returns topmost match. */
static struct swin *wm_hit_test_locked(int px, int py, int *out_part) {
    struct swin *shield = wm_active_shield_locked();
    struct swin *best = NULL;
    int best_part = WM_PART_CONTENT;
    int32_t tb_h = ca_render_server_get_titlebar_height();
    double disp_scale = (tb_h > CA_TITLEBAR_HEIGHT) ? 2.0 : 1.0;
    for (int i = 0; i < MAX_WIN; i++) {
        struct swin *w = &g_wins[i];
        if (!sls_window_is_hittable(w->used, w->onscreen, w->minimized, w->closed_by_wm,
                                    w->surface != NULL))
            continue;
        if (w->ignores_mouse_events)
            continue;
        if (shield != NULL && w->level < CA_SHIELDING_WINDOW_LEVEL)
            continue;
        if (!sls_window_input_rect_contains(px, py, w->x, w->y, w->has_input_rect, w->input_x,
                                            w->input_y, w->input_w, w->input_h))
            continue;
        int part = WM_PART_CONTENT;
        int hit = sls_hit_test_window_rect(px, py, w->x, w->y, w->w, w->h, w->titled,
                                           w->menubar_extra, w->level, tb_h, disp_scale, &part);
        if (hit) {
            if (best == NULL || w->level > best->level ||
                (w->level == best->level && w->z_order > best->z_order)) {
                best = w;
                best_part = part;
            }
        }
    }
    if (out_part != NULL)
        *out_part = best_part;
    return best;
}

static int sls_pointer_reassociate_locked(void) {
    if (g_pointer_associated == 1u && g_pointer_disassoc_conn == NULL)
        return 0;
    g_pointer_associated = 1u;
    g_pointer_disassoc_conn = NULL;
    g_pointer_disassoc_focus_wid = 0;
    return 1;
}

/* Focus moving to another connection (or losing focus) releases a
 * disassociation owned by an app, so the pointer cannot stay captured in an
 * app that is no longer active. */
static int sls_pointer_reassociate_if_unfocused_locked(void) {
    if (g_pointer_associated != 0u || g_pointer_disassoc_conn == NULL)
        return 0;
    struct sconn *owner = g_pointer_disassoc_conn;
    if (owner->dead)
        return sls_pointer_reassociate_locked();
    if (g_focused_wid == g_pointer_disassoc_focus_wid)
        return 0;
    struct swin *fw = g_focused_wid ? swin_find(g_focused_wid) : NULL;
    if (fw != NULL && fw->conn == owner) {
        g_pointer_disassoc_focus_wid = g_focused_wid;
        return 0;
    }
    return sls_pointer_reassociate_locked();
}

static void sls_pointer_note_focus_locked(void) {
    if (sls_pointer_reassociate_if_unfocused_locked())
        sls_input_publish_locked();
}

/* Shared hover and resize-cursor update for HID motion and programmatic
 * warps.  Runs with g_wlock held; returns non-zero when the effective cursor
 * shape changed and writes the new shape to out_shape. */
static int sls_pointer_update_hover_shape_locked(int32_t nx, int32_t ny, int *dirty_io,
                                                 uint32_t *out_shape) {
    int dirty = 0;
    uint32_t desired_shape = g_app_cursor_shape;
    uint32_t new_hover = 0;
    int new_part = 0;
    struct swin *hhit = NULL;
    int hpart = 0;
    int shield_active = (wm_active_shield_locked() != NULL);
    int grabbed = (g_modal_grab.active || g_modal_grab.swallow_until_up || g_grab_wid != 0 ||
                   g_grab_conn != NULL || g_drag_wid != 0 || g_resize_wid != 0 || g_ctl_wid != 0 ||
                   g_pressed_traffic_wid != 0 || (g_cursor_btn & 3u) != 0u);
    if (!shield_active && grabbed) {
        if (out_shape != NULL)
            *out_shape = g_cursor_shape;
        return 0;
    }
    if (!shield_active) {
        int mb_h = ca_render_server_get_menubar_height();
        hhit = (ny >= mb_h) ? wm_hit_test_locked(nx, ny, &hpart) : NULL;
        new_part = (hhit != NULL) ? (int)sls_wm_part_to_control_button(hpart) : 0;
        new_hover = (new_part != 0) ? hhit->wid : 0u;
        if (hhit != NULL) {
            if (hpart == WM_PART_RESIZE_L || hpart == WM_PART_RESIZE_R) {
                desired_shape = CA_CURSOR_RESIZE_EW;
            } else if (hpart == WM_PART_RESIZE_T || hpart == WM_PART_RESIZE_B) {
                desired_shape = CA_CURSOR_RESIZE_NS;
            } else if (hpart == WM_PART_RESIZE_TL || hpart == WM_PART_RESIZE_BR) {
                desired_shape = CA_CURSOR_RESIZE_NWSE;
            } else if (hpart == WM_PART_RESIZE_TR || hpart == WM_PART_RESIZE_BL) {
                desired_shape = CA_CURSOR_RESIZE_NESW;
            } else if (hpart == WM_PART_TITLEBAR ||
                       (g_app_cursor_owner_conn != NULL && hhit->conn != g_app_cursor_owner_conn)) {
                g_app_cursor_shape = CA_CURSOR_ARROW;
                g_app_cursor_owner_conn = NULL;
                g_cursor_bw = 0;
                g_cursor_bh = 0;
                desired_shape = CA_CURSOR_ARROW;
            }
        } else {
            if (g_app_cursor_shape != CA_CURSOR_ARROW || g_app_cursor_owner_conn != NULL ||
                g_cursor_bw != 0 || g_cursor_bh != 0) {
                g_app_cursor_shape = CA_CURSOR_ARROW;
                g_app_cursor_owner_conn = NULL;
                g_cursor_bw = 0;
                g_cursor_bh = 0;
            }
            desired_shape = CA_CURSOR_ARROW;
        }
    }
    int tb_h = ca_render_server_get_titlebar_height();
    int smul = (tb_h > CA_TITLEBAR_HEIGHT) ? 2 : 1;
    if (new_hover != g_hover_traffic_wid || new_part != g_hover_traffic_part) {
        struct swin *oh = g_hover_traffic_wid ? swin_find(g_hover_traffic_wid) : NULL;
        mark_win_controls_dirty_locked(oh, tb_h, smul);
        g_hover_traffic_wid = new_hover;
        g_hover_traffic_part = new_part;
        if (new_hover != 0)
            mark_win_controls_dirty_locked(hhit, tb_h, smul);
        dirty = 1;
    }
    int shape_changed = 0;
    if (desired_shape != g_cursor_shape) {
        g_cursor_shape = desired_shape;
        shape_changed = 1;
        dirty = 1;
    }
    if (out_shape != NULL)
        *out_shape = g_cursor_shape;
    if (dirty_io != NULL)
        *dirty_io |= dirty;
    return shape_changed;
}

static int sls_pointer_warp_points(float x, float y) {
    if (!isfinite(x) || !isfinite(y))
        return 1001;
    uint32_t disp_w = 0, disp_h = 0;
    float scale = 1.0f;
    ca_render_server_get_display_metrics(NULL, &disp_w, &disp_h, &scale);
    if (disp_w == 0)
        disp_w = CA_DEFAULT_DISP_WIDTH;
    if (disp_h == 0)
        disp_h = CA_DEFAULT_DISP_HEIGHT;
    if (scale < 1.0f)
        scale = 1.0f;
    double pxf = (double)x * (double)scale;
    double pyf = (double)y * (double)scale;
    if (!isfinite(pxf) || !isfinite(pyf))
        return 1001;
    double max_x = (disp_w > 1) ? (double)(disp_w - 1) : 0.0;
    double max_y = (disp_h > 1) ? (double)(disp_h - 1) : 0.0;
    if (pxf < 0.0)
        pxf = 0.0;
    if (pyf < 0.0)
        pyf = 0.0;
    if (pxf > max_x)
        pxf = max_x;
    if (pyf > max_y)
        pyf = max_y;
    int32_t nx = (int32_t)llround(pxf);
    int32_t ny = (int32_t)llround(pyf);

    int hw_cur = ca_render_server_hw_cursor_available();
    int dirty = 0;
    uint32_t new_shape = CA_CURSOR_ARROW;
    int32_t hx = 0, hy = 0, old_x = 0, old_y = 0;
    int vis = 1;
    pthread_mutex_lock(&g_wlock);
    old_x = g_cursor_x;
    old_y = g_cursor_y;
    g_cursor_x = nx;
    g_cursor_y = ny;
    g_cursor_initialized = 1;
    (void)sls_pointer_reassociate_if_unfocused_locked();
    g_pointer_delta_x = 0;
    g_pointer_delta_y = 0;
    g_abs_has_last = 1;
    g_abs_last_x = nx;
    g_abs_last_y = ny;
    if (g_cursor_obscured) {
        g_cursor_obscured = 0;
        if (cursor_visibility_recompute_locked() && !hw_cur) {
            mark_cursor_dirty(old_x, old_y);
            dirty = 1;
        }
    }

    int shape_changed = sls_pointer_update_hover_shape_locked(nx, ny, &dirty, &new_shape);
    if (!hw_cur) {
        mark_cursor_dirty(old_x, old_y);
        mark_cursor_dirty(nx, ny);
        dirty = 1;
    }
    sls_input_publish_locked();
    hx = g_cursor_hx;
    hy = g_cursor_hy;
    vis = g_cursor_visible;
    uint32_t shape = g_cursor_shape;
    pthread_mutex_unlock(&g_wlock);

    if (hw_cur) {
        if (shape_changed) {
            (void)ca_render_server_hw_cursor_set_shape(shape, &hx, &hy);
            pthread_mutex_lock(&g_wlock);
            g_cursor_hx = hx;
            g_cursor_hy = hy;
            pthread_mutex_unlock(&g_wlock);
        }
        ca_render_server_hw_cursor_update(nx, ny, hx, hy, vis);
    }
    if (dirty)
        ca_damage_notify();
    return 0;
}

static void sls_pointer_set_associated(int associated, struct sconn *conn, pid_t sender_pid) {
    pthread_mutex_lock(&g_wlock);
    if (associated) {
        g_pointer_associated = 1u;
        g_pointer_disassoc_conn = NULL;
        g_pointer_disassoc_focus_wid = 0;
    } else {
        g_pointer_associated = 0u;
        if (conn == NULL && sender_pid > 0) {
            for (struct sconn *c = g_conns; c != NULL; c = c->next) {
                if (!c->dead && c->pid == sender_pid) {
                    conn = c;
                    break;
                }
            }
        }
        g_pointer_disassoc_conn = (conn != NULL && !conn->dead) ? conn : NULL;
        g_pointer_disassoc_focus_wid = g_focused_wid;
    }
    sls_input_publish_locked();
    pthread_mutex_unlock(&g_wlock);
}

static void hid_event_cb(void *target, void *refcon, void *sender, void *event) {
    (void)target;
    (void)refcon;
    (void)sender;
    IOHIDEventRef ev = (IOHIDEventRef)event;
    if (ev == NULL) {
        deliver_event_target(NULL);
        return;
    }

    IOHIDEventType type = IOHIDEventGetType(ev);
    if (type == kIOHIDEventTypePointer) {
        uint32_t disp_w = 0, disp_h = 0;
        float disp_scale = 1.0f;
        ca_render_server_get_display_metrics(NULL, &disp_w, &disp_h, &disp_scale);
        (void)disp_scale;
        if (disp_w == 0)
            disp_w = CA_DEFAULT_DISP_WIDTH;
        if (disp_h == 0)
            disp_h = CA_DEFAULT_DISP_HEIGHT;

        double rx = IOHIDEventGetDoubleValue(ev, kIOHIDEventFieldPointerX);
        double ry = IOHIDEventGetDoubleValue(ev, kIOHIDEventFieldPointerY);
        uint32_t btn = (uint32_t)IOHIDEventGetIntegerValue(ev, kIOHIDEventFieldPointerButtonMask);
        uint64_t sid = IOHIDEventGetSenderID(ev);

        int is_abs = (IOHIDEventGetEventFlags(ev) & kIOHIDEventOptionIsAbsolute) != 0;
        if (!is_abs) {
            int is_rel = sender_in_list(g_mouse_senders, g_mouse_sender_count, sid);
            if (!is_rel) {
                int is_tab = sender_in_list(g_tablet_senders, g_tablet_sender_count, sid);
                if (!is_tab && sid != 0) {
                    refresh_hid_senders(g_hid_client);
                    is_tab = sender_in_list(g_tablet_senders, g_tablet_sender_count, sid);
                    is_rel = sender_in_list(g_mouse_senders, g_mouse_sender_count, sid);
                }
                if (is_tab)
                    is_abs = 1;
                else if (!is_rel && rx >= 0.0 && rx <= 1.0 && ry >= 0.0 && ry <= 1.0 &&
                         (rx != 0.0 || ry != 0.0))
                    is_abs = 1;
            }
        }

        struct sconn *focus_conn = NULL;
        int dirty = 0;
        pthread_mutex_lock(&g_wlock);
        sls_pointer_note_focus_locked();
        if (!g_cursor_initialized) {
            g_cursor_x = (int32_t)(disp_w / 2);
            g_cursor_y = (int32_t)(disp_h / 2);
            g_cursor_initialized = 1;
        }
        int32_t old_cx = g_cursor_x;
        int32_t old_cy = g_cursor_y;
        uint32_t old_fwid = g_focused_wid;

        int32_t nx = g_cursor_x;
        int32_t ny = g_cursor_y;
        int32_t event_dx = 0;
        int32_t event_dy = 0;
        if (is_abs) {
            /* Guard against button-only tablet SYN packets carrying (0,0): preserve live cursor. */
            if (rx == 0.0 && ry == 0.0 && btn != g_cursor_btn &&
                (g_cursor_x > 8 || g_cursor_y > 8)) {
                nx = g_cursor_x;
                ny = g_cursor_y;
            } else {
                int32_t tx = (int32_t)llround(rx * (double)(disp_w > 1 ? (disp_w - 1) : disp_w));
                int32_t ty = (int32_t)llround(ry * (double)(disp_h > 1 ? (disp_h - 1) : disp_h));
                if (g_abs_has_last) {
                    event_dx = tx - g_abs_last_x;
                    event_dy = ty - g_abs_last_y;
                } else {
                    event_dx = tx - old_cx;
                    event_dy = ty - old_cy;
                    g_abs_has_last = 1;
                }
                g_abs_last_x = tx;
                g_abs_last_y = ty;
                if (g_pointer_associated) {
                    nx = tx;
                    ny = ty;
                }
            }
        } else {
            event_dx = (int32_t)llround(rx);
            event_dy = (int32_t)llround(ry);
            if (g_pointer_associated) {
                nx = g_cursor_x + event_dx;
                ny = g_cursor_y + event_dy;
            }
        }
        if (nx < 0)
            nx = 0;
        if (ny < 0)
            ny = 0;
        if (nx >= (int32_t)disp_w)
            nx = (int32_t)disp_w - 1;
        if (ny >= (int32_t)disp_h)
            ny = (int32_t)disp_h - 1;
        g_cursor_x = nx;
        g_cursor_y = ny;
        g_pointer_delta_x = event_dx;
        g_pointer_delta_y = event_dy;
        int cursor_revealed = 0;
        if ((nx != old_cx || ny != old_cy) && g_cursor_obscured) {
            g_cursor_obscured = 0;
            cursor_revealed = cursor_visibility_recompute_locked();
        }
        int hw_cur = ca_render_server_hw_cursor_available();
        int hw_cur_moved = 0;
        int hw_cur_updated = 0;
        int hw_shape_changed = 0;
        uint32_t hw_new_shape = g_cursor_shape;
        int32_t hw_hx = g_cursor_hx;
        int32_t hw_hy = g_cursor_hy;
        int hw_vis = g_cursor_visible;
        if (nx != old_cx || ny != old_cy || cursor_revealed) {
            if (hw_cur) {
                hw_cur_moved = 1;
            } else {
                mark_cursor_dirty(old_cx, old_cy);
                mark_cursor_dirty(nx, ny);
                dirty = 1;
            }
        }

        uint32_t prev_btn = g_cursor_btn;
        uint32_t pre_grab_wid = g_grab_wid;
        uint32_t combined_btn = update_combined_buttons_locked(sid, btn);
        int left_now = (combined_btn & 1u) != 0;
        int left_prev = (prev_btn & 1u) != 0;
        int right_now = (combined_btn & 2u) != 0;
        int right_prev = (prev_btn & 2u) != 0;
        g_cursor_btn = combined_btn;
        int left_down = left_now && !left_prev;
        int left_up = !left_now && left_prev;
        int right_down = right_now && !right_prev;
        int any_btn_now = (combined_btn & 3u) != 0;
        int any_btn_down = left_down || right_down;
        int64_t event_now_ns = sky_mono_ns();
        if (left_now || left_up)
            g_press_until_ns = event_now_ns + WM_PRESS_LINGER_NS;

        int suppress_delivery = 0;
        int exclusive_delivery = 0;
        int throttle_delivery = 0;
        int pub_winlist = 0;
        int track_winlist = (any_btn_down || left_up);
        sls_winlist_snapshot_t wl_before, wl_after;
        if (track_winlist)
            wm_winlist_snapshot_locked(&wl_before);
        struct sconn *close_notify_conn = NULL;
        pid_t close_term_pid = 0;
        uint32_t dismissed_grab_wid = 0u;
        uint32_t dismissed_grab_reason = CA_GRAB_DISMISS_NONE;
        struct sconn *dismiss_wake_conn = NULL;
        int modal_grab_handled = 0;
        int tb_h = ca_render_server_get_titlebar_height();
        int smul = (tb_h > CA_TITLEBAR_HEIGHT) ? 2 : 1;
        struct swin *active_shield = wm_active_shield_locked();
        if (active_shield == NULL) {
            if (g_modal_grab.active && (g_modal_grab_conn == NULL || g_modal_grab_conn->dead)) {
                if (sls_modal_grab_force_clear(&g_modal_grab, &dismissed_grab_wid)) {
                    g_modal_grab_conn = NULL;
                    dismissed_grab_reason = CA_GRAB_DISMISS_OWNER_EXIT;
                }
            }
            if (g_modal_grab.swallow_until_up) {
                (void)sls_modal_grab_on_pointer_motion_or_up(&g_modal_grab, any_btn_now,
                                                             event_now_ns, WM_PRESS_LINGER_NS);
                suppress_delivery = 1;
                modal_grab_handled = 1;
            } else if (g_modal_grab.active) {
                modal_grab_handled = 1;
                if (any_btn_down) {
                    uint32_t hit_owner_wid = 0u;
                    int in_owner = wm_modal_grab_point_in_owner_locked(
                        nx, ny, g_modal_grab_conn, g_modal_grab.wid, g_modal_grab.flags,
                        &hit_owner_wid);
                    sls_modal_grab_down_t res =
                        sls_modal_grab_on_pointer_down(&g_modal_grab, in_owner, event_now_ns,
                                                       WM_PRESS_LINGER_NS, &dismissed_grab_wid);
                    if (res == SLS_MODAL_GRAB_DOWN_INSIDE) {
                        focus_conn = g_modal_grab_conn;
                        exclusive_delivery = 1;
                        g_drag_wid = 0;
                        g_resize_wid = 0;
                        g_ctl_wid = 0;
                        if (left_down) {
                            g_grab_wid = hit_owner_wid ? hit_owner_wid : g_modal_grab.wid;
                            g_grab_conn = g_modal_grab_conn;
                        }
                    } else if (res == SLS_MODAL_GRAB_DOWN_DISMISS) {
                        struct sconn *old_owner = g_modal_grab_conn;
                        g_modal_grab_conn = NULL;
                        dismissed_grab_reason = CA_GRAB_DISMISS_OUTSIDE_CLICK;
                        if (old_owner != NULL && !old_owner->dead) {
                            old_owner->refcnt++;
                            dismiss_wake_conn = old_owner;
                        }
                        g_drag_wid = 0;
                        g_resize_wid = 0;
                        g_ctl_wid = 0;
                        wm_clear_grab_locked();
                        suppress_delivery = 1;
                    } else {
                        suppress_delivery = 1;
                    }
                } else {
                    if (!left_now && (g_grab_wid != 0 || g_grab_conn != NULL))
                        wm_clear_grab_locked();
                    focus_conn = g_modal_grab_conn;
                    exclusive_delivery = 1;
                }
            } else if (any_btn_down) {
                (void)sls_modal_grab_on_pointer_down(&g_modal_grab, 0, event_now_ns,
                                                     WM_PRESS_LINGER_NS, NULL);
            }
        }
        if (modal_grab_handled) {
            /* Modal grab consumed or routed this pointer event; windows below stay untouched. */
        } else if (active_shield != NULL) {
            focus_conn = active_shield->conn;
            exclusive_delivery = 1;
            if (left_down) {
                int part = 0;
                struct swin *hit = wm_hit_test_locked(nx, ny, &part);
                if (hit == NULL)
                    g_shield_blocked_events++;
                g_drag_wid = 0;
                g_resize_wid = 0;
                g_pressed_traffic_wid = 0;
                g_pressed_traffic_part = 0;
                wm_clear_grab_locked();
            } else if (left_up) {
                g_drag_wid = 0;
                g_resize_wid = 0;
                g_pressed_traffic_wid = 0;
                g_pressed_traffic_part = 0;
                wm_clear_grab_locked();
            }
        } else if (left_down) {
            g_ctl_wid = 0;
            uint32_t old_pw = g_pressed_traffic_wid;
            int old_pp = g_pressed_traffic_part;
            g_pressed_traffic_wid = 0;
            g_pressed_traffic_part = 0;
            if (ny >= ca_render_server_get_menubar_height()) {
                int part = 0;
                struct swin *hit = wm_hit_test_locked(nx, ny, &part);
                if (hit != NULL) {
                    focus_conn = hit->conn;
                    exclusive_delivery = 1;
                    g_press_win = (ca_win_info_t){.wid = hit->wid,
                                                  .x = hit->x,
                                                  .y = hit->y,
                                                  .w = hit->w,
                                                  .h = hit->h,
                                                  .level = hit->level,
                                                  .onscreen = 1,
                                                  .titled = (uint32_t)hit->titled};
                    sls_win_info_fill_owner(&g_press_win,
                                            (hit->conn != NULL) ? (int32_t)hit->conn->pid : 0,
                                            (hit->conn != NULL) ? hit->conn->app_name : NULL);
                    int raw_btn = (int)sls_wm_part_to_control_button(part);
                    if (raw_btn != 0) {
                        g_pressed_traffic_wid = hit->wid;
                        g_pressed_traffic_part = raw_btn;
                        if (g_hover_traffic_wid != hit->wid || g_hover_traffic_part != raw_btn) {
                            struct swin *oh =
                                g_hover_traffic_wid ? swin_find(g_hover_traffic_wid) : NULL;
                            mark_win_controls_dirty_locked(oh, tb_h, smul);
                            g_hover_traffic_wid = hit->wid;
                            g_hover_traffic_part = raw_btn;
                        }
                    }
                    if (old_pw != g_pressed_traffic_wid || old_pp != g_pressed_traffic_part) {
                        struct swin *op = old_pw ? swin_find(old_pw) : NULL;
                        mark_win_controls_dirty_locked(op, tb_h, smul);
                        if (raw_btn != 0)
                            mark_win_controls_dirty_locked(hit, tb_h, smul);
                        dirty = 1;
                    }
                    /* App-drawn Close/Zoom belong to the app: it gets this click from hidd and
                     * may veto, prompt to save, or quit. Minimize stays here because AppKit's
                     * miniaturize: does not reach the server. */
                    if (!hit->titled && (part == WM_PART_CLOSE || part == WM_PART_ZOOM))
                        part = WM_PART_CONTENT;
                    if (part == WM_PART_CLOSE || part == WM_PART_MINIMIZE || part == WM_PART_ZOOM) {
                        /* Act on release: hiding the window on press would hand this same
                         * press to whatever window is underneath. */
                        g_drag_wid = 0;
                        g_resize_wid = 0;
                        wm_clear_grab_locked();
                        g_ctl_wid = hit->wid;
                        g_ctl_part = part;
                        suppress_delivery = 1;
                    } else if (part >= WM_PART_RESIZE_L) {
                        if (!hit->menubar_extra && hit->level < 20 &&
                            wm_active_shield_locked() == NULL) {
                            wm_note_focus_key_locked(hit);
                            if (hit->wid != g_focused_wid) {
                                wm_raise_app_windows_locked(hit);
                                g_focused_wid = hit->wid;
                            } else {
                                (void)wm_ensure_focused_topmost_locked(hit);
                            }
                        } else if (hit->wid != g_focused_wid) {
                            hit->z_order = ++g_next_z;
                        }
                        g_drag_wid = 0;
                        g_resize_wid = hit->wid;
                        g_grab_wid = hit->wid;
                        g_grab_conn = hit->conn;
                        g_resize_part = part;
                        g_resize_start_mx = nx;
                        g_resize_start_my = ny;
                        g_resize_orig_x = hit->x;
                        g_resize_orig_y = hit->y;
                        g_resize_orig_w = hit->w;
                        g_resize_orig_h = hit->h;
                        hit->live_resizing = 1;
                        hit->resize_blit_latched = 1;
                        hit->resize_blit_part = part;
                        int32_t start_sw = 0, start_sh = 0;
                        if (hit->surface != NULL) {
                            start_sw = (int32_t)IOSurfaceGetWidth(hit->surface);
                            start_sh = (int32_t)IOSurfaceGetHeight(hit->surface);
                        }
                        hit->resize_scale_num_w = hit->w > 0 ? hit->w : 1;
                        hit->resize_scale_den_w = start_sw > 0 ? start_sw : hit->resize_scale_num_w;
                        hit->resize_scale_num_h = hit->h > 0 ? hit->h : 1;
                        hit->resize_scale_den_h = start_sh > 0 ? start_sh : hit->resize_scale_num_h;
                        mark_win_dirty_locked(hit);
                        dirty = 1;
                        suppress_delivery = 1;
                        fprintf(stderr, "W7SKY wm resize-start wid=%u part=%d rect=(%d,%d,%d,%d)\n",
                                hit->wid, part, hit->x, hit->y, hit->w, hit->h);
                    } else if (part == WM_PART_TITLEBAR) {
                        if (!hit->menubar_extra && hit->level < 20 &&
                            wm_active_shield_locked() == NULL) {
                            wm_note_focus_key_locked(hit);
                            if (hit->wid != g_focused_wid) {
                                wm_raise_app_windows_locked(hit);
                                g_focused_wid = hit->wid;
                            } else {
                                (void)wm_ensure_focused_topmost_locked(hit);
                            }
                        } else if (hit->wid != g_focused_wid) {
                            hit->z_order = ++g_next_z;
                        }
                        g_drag_wid = hit->wid;
                        g_resize_wid = 0;
                        g_grab_wid = hit->wid;
                        g_grab_conn = hit->conn;
                        g_drag_off_x = nx - hit->x;
                        g_drag_off_y = ny - hit->y;
                        mark_win_shadow_dirty_locked(hit);
                        dirty = 1;
                        suppress_delivery = 1;
                        fprintf(stderr, "W7SKY wm drag-start wid=%u at (%d,%d) origin=(%d,%d)\n",
                                hit->wid, nx, ny, hit->x, hit->y);
                    } else {
                        g_drag_wid = 0;
                        g_resize_wid = 0;
                        g_grab_wid = hit->wid;
                        g_grab_conn = hit->conn;
                        /* P2-LIVE-39: fresh left_down body click always raises/focuses hit. */
                        if (!hit->menubar_extra && hit->level < 20 &&
                            wm_active_shield_locked() == NULL) {
                            wm_note_focus_key_locked(hit);
                            if (hit->wid != g_focused_wid) {
                                wm_raise_app_windows_locked(hit);
                                g_focused_wid = hit->wid;
                                dirty = 1;
                                fprintf(stderr, "W7SKY wm focus-raise wid=%u at (%d,%d)\n",
                                        hit->wid, nx, ny);
                            } else if (wm_ensure_focused_topmost_locked(hit)) {
                                dirty = 1;
                                fprintf(stderr, "W7SKY wm focus-reassert wid=%u at (%d,%d)\n",
                                        hit->wid, nx, ny);
                            }
                        }
                    }
                } else {
                    g_drag_wid = 0;
                    g_resize_wid = 0;
                    wm_clear_grab_locked();
                }
            } else {
                /* Click in 26px top menu bar: wake SystemUIServer menubar_extra if hit */
                g_drag_wid = 0;
                g_resize_wid = 0;
                wm_clear_grab_locked();
                for (int i = 0; i < MAX_WIN; i++) {
                    struct swin *mw = &g_wins[i];
                    if (mw->used && mw->onscreen && mw->menubar_extra && nx >= mw->x &&
                        nx < mw->x + mw->w && ny >= mw->y && ny < mw->y + mw->h) {
                        focus_conn = mw->conn;
                        g_grab_wid = mw->wid;
                        g_grab_conn = mw->conn;
                        exclusive_delivery = 1;
                        break;
                    }
                }
            }
        } else if (left_now && g_resize_wid != 0) {
            struct swin *rw = swin_find(g_resize_wid);
            if (rw != NULL && rw->onscreen) {
                int dx = nx - g_resize_start_mx;
                int dy = ny - g_resize_start_my;
                int rx = g_resize_orig_x;
                int ry = g_resize_orig_y;
                int r_w = g_resize_orig_w;
                int r_h = g_resize_orig_h;
                int32_t emin_w = 0, emin_h = 0, emax_w = 0, emax_h = 0;
                sls_effective_size_limits(rw->min_w, rw->min_h, rw->max_w, rw->max_h, &emin_w,
                                          &emin_h, &emax_w, &emax_h);
                if (g_resize_part == WM_PART_RESIZE_R || g_resize_part == WM_PART_RESIZE_TR ||
                    g_resize_part == WM_PART_RESIZE_BR) {
                    r_w = g_resize_orig_w + dx;
                    if (r_w < emin_w)
                        r_w = emin_w;
                    if (emax_w > 0 && r_w > emax_w)
                        r_w = emax_w;
                }
                if (g_resize_part == WM_PART_RESIZE_B || g_resize_part == WM_PART_RESIZE_BL ||
                    g_resize_part == WM_PART_RESIZE_BR) {
                    r_h = g_resize_orig_h + dy;
                    if (r_h < emin_h)
                        r_h = emin_h;
                    if (emax_h > 0 && r_h > emax_h)
                        r_h = emax_h;
                }
                if (g_resize_part == WM_PART_RESIZE_L || g_resize_part == WM_PART_RESIZE_TL ||
                    g_resize_part == WM_PART_RESIZE_BL) {
                    int right_edge = g_resize_orig_x + g_resize_orig_w;
                    rx = g_resize_orig_x + dx;
                    r_w = right_edge - rx;
                    if (r_w < emin_w) {
                        r_w = emin_w;
                        rx = right_edge - emin_w;
                    } else if (emax_w > 0 && r_w > emax_w) {
                        r_w = emax_w;
                        rx = right_edge - emax_w;
                    }
                }
                if (g_resize_part == WM_PART_RESIZE_T || g_resize_part == WM_PART_RESIZE_TL ||
                    g_resize_part == WM_PART_RESIZE_TR) {
                    int bot_edge = g_resize_orig_y + g_resize_orig_h;
                    ry = sls_clamp_win_y(g_resize_orig_y + dy, r_w,
                                         bot_edge - (g_resize_orig_y + dy), rw->titled,
                                         rw->menubar_extra, rw->level);
                    r_h = bot_edge - ry;
                    if (r_h < emin_h) {
                        r_h = emin_h;
                        ry = bot_edge - emin_h;
                    } else if (emax_h > 0 && r_h > emax_h) {
                        r_h = emax_h;
                        ry = bot_edge - emax_h;
                    }
                }
                if (rx != rw->x || ry != rw->y || r_w != rw->w || r_h != rw->h) {
                    int32_t ox = rw->x, oy = rw->y, ow = rw->w, oh = rw->h;
                    rw->x = rx;
                    rw->y = ry;
                    rw->w = r_w;
                    rw->h = r_h;
                    rw->zoomed = 0;
                    rw->resize_seq++;
                    rw->resize_pin_until_ns = sky_mono_ns() + 32000000LL;
                    mark_win_move_dirty_locked(rw, ox, oy, ow, oh);
                    dirty = 1;
                }
                focus_conn = rw->conn;
                exclusive_delivery = 1;
                throttle_delivery = 1;
            } else {
                g_resize_wid = 0;
                wm_clear_grab_locked();
                suppress_delivery = 1;
            }
        } else if (left_now && g_drag_wid != 0) {
            struct swin *dw = swin_find(g_drag_wid);
            if (dw != NULL && dw->onscreen) {
                int wx = nx - g_drag_off_x;
                int wy = sls_clamp_win_y(ny - g_drag_off_y, dw->w, dw->h, dw->titled,
                                         dw->menubar_extra, dw->level);
                if (wy > (int)disp_h - 20)
                    wy = (int)disp_h - 20;
                if (wx < -(dw->w - 32))
                    wx = -(dw->w - 32);
                if (wx > (int)disp_w - 32)
                    wx = (int)disp_w - 32;
                if (wx != dw->x || wy != dw->y) {
                    int32_t ox = dw->x, oy = dw->y;
                    dw->x = wx;
                    dw->y = wy;
                    mark_win_move_dirty_locked(dw, ox, oy, dw->w, dw->h);
                    dirty = 1;
                }
            } else {
                g_drag_wid = 0;
                wm_clear_grab_locked();
            }
            suppress_delivery = 1;
        } else if (left_now && g_grab_wid != 0) {
            struct swin *gw = swin_find(g_grab_wid);
            if (gw != NULL && gw->onscreen && gw->conn != NULL && !gw->conn->dead) {
                focus_conn = gw->conn;
                exclusive_delivery = 1;
            } else if (g_grab_conn != NULL && !g_grab_conn->dead) {
                focus_conn = g_grab_conn;
                exclusive_delivery = 1;
            } else {
                wm_clear_grab_locked();
                suppress_delivery = 1;
            }
            if (g_pressed_traffic_wid != 0) {
                int hpart = 0;
                int mb_h = ca_render_server_get_menubar_height();
                struct swin *hhit = (ny >= mb_h) ? wm_hit_test_locked(nx, ny, &hpart) : NULL;
                int over_same =
                    (hhit != NULL && hhit->wid == g_pressed_traffic_wid &&
                     (int)sls_wm_part_to_control_button(hpart) == g_pressed_traffic_part);
                uint32_t new_hover = over_same ? g_pressed_traffic_wid : 0u;
                int new_part = over_same ? g_pressed_traffic_part : 0;
                if (new_hover != g_hover_traffic_wid || new_part != g_hover_traffic_part) {
                    struct swin *oh = g_hover_traffic_wid ? swin_find(g_hover_traffic_wid) : NULL;
                    mark_win_controls_dirty_locked(oh, tb_h, smul);
                    g_hover_traffic_wid = new_hover;
                    g_hover_traffic_part = new_part;
                    if (new_hover != 0)
                        mark_win_controls_dirty_locked(hhit, tb_h, smul);
                    dirty = 1;
                }
            }
        } else if (left_now && g_ctl_wid != 0) {
            suppress_delivery = 1;
            if (g_pressed_traffic_wid != 0) {
                int hpart = 0;
                int mb_h = ca_render_server_get_menubar_height();
                struct swin *hhit = (ny >= mb_h) ? wm_hit_test_locked(nx, ny, &hpart) : NULL;
                int over_same =
                    (hhit != NULL && hhit->wid == g_pressed_traffic_wid &&
                     (int)sls_wm_part_to_control_button(hpart) == g_pressed_traffic_part);
                uint32_t new_hover = over_same ? g_pressed_traffic_wid : 0u;
                int new_part = over_same ? g_pressed_traffic_part : 0;
                if (new_hover != g_hover_traffic_wid || new_part != g_hover_traffic_part) {
                    struct swin *oh = g_hover_traffic_wid ? swin_find(g_hover_traffic_wid) : NULL;
                    mark_win_controls_dirty_locked(oh, tb_h, smul);
                    g_hover_traffic_wid = new_hover;
                    g_hover_traffic_part = new_part;
                    if (new_hover != 0)
                        mark_win_controls_dirty_locked(hhit, tb_h, smul);
                    dirty = 1;
                }
            }
        } else if (left_up && g_ctl_wid != 0) {
            int part = 0;
            struct swin *hit = wm_hit_test_locked(nx, ny, &part);
            suppress_delivery = 1;
            if (hit != NULL && hit->wid == g_ctl_wid && part == g_ctl_part) {
                if (part == WM_PART_CLOSE) {
                    struct sconn *close_conn = hit->conn;
                    int close_titled = hit->titled;
                    mark_win_dirty_locked(hit);
                    hit->onscreen = 0;
                    hit->minimized = 0;
                    hit->closed_by_wm = 1;
                    wm_clear_window_pointer_state_locked(hit->wid);
                    wm_clear_grab_locked();
                    wm_recompute_focus_locked();
                    /* P2-LIVE-42: notify client of SSD close and gracefully terminate
                     * when this was the process's last onscreen normal window. */
                    int remaining_onscreen = 0;
                    if (close_conn != NULL) {
                        for (int ci = 0; ci < MAX_WIN; ci++) {
                            const struct swin *cw = &g_wins[ci];
                            int same_owner = (cw->conn == close_conn) ||
                                             (close_conn->pid > 1 && cw->conn != NULL &&
                                              !cw->conn->dead && cw->conn->pid == close_conn->pid);
                            if (cw->used && same_owner && (cw->onscreen || cw->minimized) &&
                                !cw->closed_by_wm && !cw->menubar_extra && cw->level < 20) {
                                remaining_onscreen++;
                            }
                        }
                        if (!close_conn->dead) {
                            close_notify_conn = close_conn;
                            if (sls_ssd_close_should_terminate(
                                    close_titled, (int32_t)close_conn->pid, (int32_t)getpid(),
                                    remaining_onscreen)) {
                                close_term_pid = close_conn->pid;
                            }
                        }
                    }
                    dirty = 1;
                    suppress_delivery = 1;
                    fprintf(stderr, "W7SKY wm close wid=%u at (%d,%d) focus=%u term_pid=%d\n",
                            hit->wid, nx, ny, g_focused_wid, (int)close_term_pid);
                } else if (part == WM_PART_MINIMIZE) {
                    start_minimize_anim_locked(hit, disp_w, disp_h);
                    mark_win_dirty_locked(hit);
                    hit->onscreen = 0;
                    hit->minimized = 1;
                    wm_clear_window_pointer_state_locked(hit->wid);
                    wm_clear_grab_locked();
                    wm_recompute_focus_locked();
                    dirty = 1;
                    suppress_delivery = 1;
                    fprintf(stderr, "W7SKY wm minimize wid=%u at (%d,%d) focus=%u\n", hit->wid, nx,
                            ny, g_focused_wid);
                } else if (part == WM_PART_ZOOM) {
                    g_drag_wid = 0;
                    g_resize_wid = 0;
                    wm_clear_grab_locked();
                    wm_toggle_zoom_locked(hit, disp_w, disp_h);
                    dirty = 1;
                    suppress_delivery = 1;
                }
            }
            g_ctl_wid = 0;
            if (g_pressed_traffic_wid != 0) {
                struct swin *op = swin_find(g_pressed_traffic_wid);
                mark_win_controls_dirty_locked(op, tb_h, smul);
                g_pressed_traffic_wid = 0;
                g_pressed_traffic_part = 0;
                dirty = 1;
            }
            { /* Recompute live hover immediately after control release. */
                int mb_h = ca_render_server_get_menubar_height();
                int hpart = 0;
                struct swin *hhit = (ny >= mb_h) ? wm_hit_test_locked(nx, ny, &hpart) : NULL;
                int new_part = (hhit != NULL) ? (int)sls_wm_part_to_control_button(hpart) : 0;
                uint32_t new_hover = (new_part != 0) ? hhit->wid : 0u;
                if (new_hover != g_hover_traffic_wid || new_part != g_hover_traffic_part) {
                    struct swin *oh = g_hover_traffic_wid ? swin_find(g_hover_traffic_wid) : NULL;
                    mark_win_controls_dirty_locked(oh, tb_h, smul);
                    g_hover_traffic_wid = new_hover;
                    g_hover_traffic_part = new_part;
                    if (new_hover != 0)
                        mark_win_controls_dirty_locked(hhit, tb_h, smul);
                    dirty = 1;
                }
            }
        } else if (left_up) {
            int was_wm_drag = (g_drag_wid != 0);
            int was_wm_resize = (g_resize_wid != 0);
            struct sconn *grab_conn = g_grab_conn;
            if (g_resize_wid != 0) {
                struct swin *rw = swin_find(g_resize_wid);
                if (rw != NULL) {
                    rw->live_resizing = 0;
                    if (rw->resize_blit_latched && rw->surface != NULL &&
                        ca_resize_surface_matches_frame(
                            rw->w, rw->h, (int32_t)IOSurfaceGetWidth(rw->surface),
                            (int32_t)IOSurfaceGetHeight(rw->surface), rw->resize_scale_num_w,
                            rw->resize_scale_den_w, rw->resize_scale_num_h,
                            rw->resize_scale_den_h)) {
                        rw->resize_blit_latched = 0;
                    }
                    rw->resize_pin_until_ns = sky_mono_ns() + 32000000LL;
                    mark_win_dirty_locked(rw);
                    dirty = 1;
                    fprintf(stderr, "W7SKY wm resize-end wid=%u rect=(%d,%d,%d,%d) seq=%u\n",
                            rw->wid, rw->x, rw->y, rw->w, rw->h, rw->resize_seq);
                    focus_conn = rw->conn;
                    exclusive_delivery = 1;
                } else {
                    suppress_delivery = 1;
                }
                g_resize_wid = 0;
            }
            if (g_drag_wid != 0) {
                struct swin *dw = swin_find(g_drag_wid);
                g_drag_wid = 0;
                if (dw != NULL) {
                    fprintf(stderr, "W7SKY wm drag-end wid=%u origin=(%d,%d)\n", dw->wid, dw->x,
                            dw->y);
                    mark_win_shadow_dirty_locked(dw);
                    dirty = 1;
                }
                suppress_delivery = 1;
            }
            if (!was_wm_drag && !was_wm_resize && (g_grab_wid != 0 || grab_conn != NULL)) {
                focus_conn = grab_conn;
                exclusive_delivery = 1;
            }
            wm_clear_grab_locked();
            if (g_pressed_traffic_wid != 0) {
                struct swin *op = swin_find(g_pressed_traffic_wid);
                mark_win_controls_dirty_locked(op, tb_h, smul);
                g_pressed_traffic_wid = 0;
                g_pressed_traffic_part = 0;
                dirty = 1;
            }
            { /* Recompute live hover immediately after button release. */
                int mb_h = ca_render_server_get_menubar_height();
                int hpart = 0;
                struct swin *hhit = (ny >= mb_h) ? wm_hit_test_locked(nx, ny, &hpart) : NULL;
                int new_part = (hhit != NULL) ? (int)sls_wm_part_to_control_button(hpart) : 0;
                uint32_t new_hover = (new_part != 0) ? hhit->wid : 0u;
                if (new_hover != g_hover_traffic_wid || new_part != g_hover_traffic_part) {
                    struct swin *oh = g_hover_traffic_wid ? swin_find(g_hover_traffic_wid) : NULL;
                    mark_win_controls_dirty_locked(oh, tb_h, smul);
                    g_hover_traffic_wid = new_hover;
                    g_hover_traffic_part = new_part;
                    if (new_hover != 0)
                        mark_win_controls_dirty_locked(hhit, tb_h, smul);
                    dirty = 1;
                }
            }
        } else if (!left_now) {
            if (g_grab_wid != 0 || g_grab_conn != NULL)
                wm_clear_grab_locked();
            uint32_t new_shape = g_cursor_shape;
            if (sls_pointer_update_hover_shape_locked(nx, ny, &dirty, &new_shape)) {
                if (hw_cur) {
                    hw_shape_changed = 1;
                    hw_new_shape = new_shape;
                    hw_cur_updated = 1;
                } else {
                    mark_cursor_dirty(nx, ny);
                    dirty = 1;
                }
            }
        }
        if (old_fwid != g_focused_wid) {
            mark_focus_transition_locked(old_fwid, g_focused_wid);
            dirty = 1;
        }
        if (!exclusive_delivery && !suppress_delivery && focus_conn == NULL && g_focused_wid != 0) {
            struct swin *fw = swin_find(g_focused_wid);
            if (fw != NULL)
                focus_conn = fw->conn;
        }
        int seq = 0;
        int delivered = 0;
        if (close_notify_conn != NULL) {
            delivered = deliver_event_locked(close_notify_conn, 0, &seq);
        } else if (suppress_delivery) {
            g_event_seq++;
            seq = g_event_seq;
        } else if (throttle_delivery) {
            int64_t now_ns = sky_mono_ns();
            if (now_ns - g_last_resize_wake_ns >= 16666667LL) {
                g_last_resize_wake_ns = now_ns;
                delivered = deliver_event_locked(focus_conn, !exclusive_delivery, &seq);
            }
        } else {
            delivered = deliver_event_locked(focus_conn, !exclusive_delivery, &seq);
        }
        /* P2-LIVE-43: preserve exact button-down/button-up coordinates across
         * subsequent pointer motion events. */
        if (!suppress_delivery && combined_btn != prev_btn) {
            uint32_t trans_wid =
                g_grab_wid ? g_grab_wid : (pre_grab_wid ? pre_grab_wid : g_focused_wid);
            (void)sls_ptr_queue_push_event(&g_ptr_transitions, trans_wid, nx, ny, combined_btn,
                                           prev_btn, (uint32_t)seq);
        }
        dnd_pending_ev_t dnd_evs[4];
        int dnd_nevs = 0;
        IOSurfaceRef dnd_rel = NULL;
        if (g_dnd.active) {
            if (left_up) {
                dirty |= dnd_update_position_locked(nx, ny, dnd_evs, &dnd_nevs, 4);
                if (g_dnd.target_wid != 0 && g_dnd.target_conn != NULL) {
                    dnd_queue_event_locked(dnd_evs, &dnd_nevs, 4, g_dnd.target_conn,
                                           SLS_EVT_DRAG_DROP, g_dnd.target_wid, nx, ny,
                                           g_dnd.allowed_ops, g_dnd.accepted_op, 1);
                } else {
                    dnd_rel = dnd_finish_locked(0, 0, 0, dnd_evs, &dnd_nevs, 4);
                    dirty = 1;
                }
            } else {
                dirty |= dnd_update_position_locked(nx, ny, dnd_evs, &dnd_nevs, 4);
            }
        }
        if (track_winlist) {
            wm_winlist_snapshot_locked(&wl_after);
            pub_winlist = sls_winlist_snapshot_changed(&wl_before, &wl_after);
        }
        int pub_focus = sls_focus_notify_needed_locked();
        int pub_shield = sls_shield_notify_needed_locked();
        pthread_mutex_unlock(&g_wlock);
        if (pub_focus)
            sls_focus_notify_publish();
        if (pub_shield)
            sls_shield_notify_publish();
        if (pub_winlist)
            sls_window_list_notify_publish();
        if (dismissed_grab_wid != 0u)
            sls_modal_grab_notify_dismissed(dismissed_grab_wid, dismissed_grab_reason);
        if (dismiss_wake_conn != NULL) {
            deliver_event_target(dismiss_wake_conn);
            sconn_release(dismiss_wake_conn);
        }

        if (close_term_pid > 1) {
            (void)kill(close_term_pid, SIGTERM);
        }

        if (dnd_rel != NULL)
            release_win_surface(dnd_rel);
        dnd_flush_events(dnd_evs, dnd_nevs);

        if (hw_shape_changed) {
            (void)ca_render_server_hw_cursor_set_shape(hw_new_shape, &hw_hx, &hw_hy);
            pthread_mutex_lock(&g_wlock);
            g_cursor_hx = hw_hx;
            g_cursor_hy = hw_hy;
            pthread_mutex_unlock(&g_wlock);
        }
        if (hw_cur_updated)
            ca_render_server_hw_cursor_update(nx, ny, hw_hx, hw_hy, hw_vis);
        else if (hw_cur_moved)
            ca_render_server_hw_cursor_move(nx, ny);
        if (dirty)
            ca_damage_notify();
        if ((left_down || left_up) && sky_log_input_events_enabled()) {
            fprintf(stderr, "W7SKY event seq=%d delivered=%d\n", seq, delivered);
        }
        return;
    }

    if (type == kIOHIDEventTypeKeyboard) {
        static pid_t g_beacon_spawn_pid = 0;
        static int64_t g_beacon_last_spawn_ns = 0;
        CFIndex usage = IOHIDEventGetIntegerValue(ev, kIOHIDEventFieldKeyboardUsage);
        CFIndex down = IOHIDEventGetIntegerValue(ev, kIOHIDEventFieldKeyboardDown);
        CFIndex usage_page = IOHIDEventGetIntegerValue(ev, kIOHIDEventFieldKeyboardUsagePage);
        uint64_t sid = IOHIDEventGetSenderID(ev);
        struct sconn *focus_conn = NULL;
        struct sconn *wake_conn = NULL;
        uint32_t fwid = 0;
        int dirty = 0;
        int pub_winlist = 0;
        int consumed = 0;
        int trigger_lock = 0;
        int trigger_screenshot = 0;
        int beacon_action = 0; /* 1=toggle notify, 2=launch posix_spawn */
        pid_t beacon_pid = 0;
        pthread_mutex_lock(&g_wlock);
        if ((usage_page == 0x07 || usage_page == 0) && usage >= 0 && usage <= 0xFFFF)
            update_key_state_locked(sid, (uint32_t)usage, down != 0);
        struct swin *active_shield = wm_active_shield_locked();
        int cmd_before = g_switcher.cmd_left || g_switcher.cmd_right;
        int track_winlist = (cmd_before || g_switcher.active);
        sls_winlist_snapshot_t wl_before, wl_after;
        if (track_winlist)
            wm_winlist_snapshot_locked(&wl_before);
        if (cmd_before && usage == 0x2B && down != 0 && active_shield == NULL) {
            wm_collect_switcher_apps_locked();
        }
        sls_switcher_key_action_t sw_act =
            sls_switcher_handle_key(&g_switcher, (uint32_t)usage, down != 0 ? 1 : 0,
                                    active_shield != NULL ? 1 : 0, g_switcher.count, &consumed);
        int cmd_held = g_switcher.cmd_left || g_switcher.cmd_right;

        switch (sw_act) {
        case SLS_SW_ACT_SHIELD_BLOCKED:
            g_shield_blocked_events++;
            break;
        case SLS_SW_ACT_LOCK_SCREEN:
            trigger_lock = 1;
            fprintf(stderr, "W7SKY wm ctrl-cmd-q lock-screen\n");
            break;
        case SLS_SW_ACT_SCREENSHOT:
            trigger_screenshot = 1;
            fprintf(stderr, "W7SKY wm cmd-shift-s screenshot\n");
            break;
        case SLS_SW_ACT_TOGGLE_BEACON: {
            int64_t now_ns = sky_mono_ns();
            for (struct sconn *c = g_conns; c != NULL; c = c->next) {
                if (c->dead || c->pid <= 0)
                    continue;
                if (strcasecmp(c->app_name, "Beacon") == 0 && kill(c->pid, 0) == 0) {
                    beacon_pid = c->pid;
                    break;
                }
            }
            if (beacon_pid <= 0) {
                for (int i = 0; i < MAX_WIN; i++) {
                    struct swin *w = &g_wins[i];
                    if (!w->used || w->conn == NULL || w->conn->dead || w->conn->pid <= 0)
                        continue;
                    if ((strcasecmp(w->title, "Beacon") == 0 ||
                         strcasecmp(w->conn->app_name, "Beacon") == 0) &&
                        kill(w->conn->pid, 0) == 0) {
                        beacon_pid = w->conn->pid;
                        break;
                    }
                }
            }
            if (beacon_pid > 0) {
                g_beacon_spawn_pid = beacon_pid;
                beacon_action = 1;
                fprintf(stderr, "W7SKY wm cmd-space beacon toggle pid=%d\n", (int)beacon_pid);
            } else {
                if (g_beacon_spawn_pid > 0 && kill(g_beacon_spawn_pid, 0) != 0) {
                    g_beacon_spawn_pid = 0;
                }
                if (g_beacon_spawn_pid > 0) {
                    beacon_action = 1;
                    beacon_pid = g_beacon_spawn_pid;
                    fprintf(stderr, "W7SKY wm cmd-space beacon toggle pending pid=%d\n",
                            (int)beacon_pid);
                } else if (now_ns - g_beacon_last_spawn_ns < 1500000000LL) {
                    fprintf(stderr, "W7SKY wm cmd-space beacon launch debounced\n");
                } else {
                    g_beacon_last_spawn_ns = now_ns;
                    beacon_action = 2;
                }
            }
            break;
        }
        case SLS_SW_ACT_OPEN_OR_STEP:
            wm_mark_switcher_dirty_locked();
            dirty = 1;
            fprintf(stderr, "W7SKY wm cmd-tab open idx=%d/%d app=%s\n", g_switcher.selected,
                    g_switcher.count, g_switcher_apps[g_switcher.selected]);
            break;
        case SLS_SW_ACT_COMMIT:
            wake_conn = wm_commit_switcher_locked(0);
            dirty = 1;
            break;
        case SLS_SW_ACT_CANCEL:
            wm_mark_switcher_dirty_locked();
            dirty = 1;
            break;
        case SLS_SW_ACT_SWALLOW:
            /* Swallowed Tab/Esc key-up or stray key while HUD is open: do not wake client. */
            break;
        case SLS_SW_ACT_NONE:
        default:
            if (active_shield == NULL && usage == 0x29 && down != 0 && g_dnd.active) {
                /* Escape: cancel active cross-process drag session */
                dnd_pending_ev_t cevs[4];
                int cnevs = 0;
                IOSurfaceRef crel = dnd_finish_locked(0, 0, 1, cevs, &cnevs, 4);
                dirty = 1;
                consumed = 1;
                pthread_mutex_unlock(&g_wlock);
                if (crel != NULL)
                    release_win_surface(crel);
                dnd_flush_events(cevs, cnevs);
                ca_damage_notify();
                return;
            } else if (active_shield == NULL && cmd_held && usage == 0x35 && down != 0 &&
                       !g_switcher.active) {
                /* Cmd+`: cycle windows of the same app */
                struct swin *cur = g_focused_wid ? swin_find(g_focused_wid) : NULL;
                if (cur != NULL && cur->conn != NULL) {
                    struct swin *next_w = NULL;
                    for (int i = 0; i < MAX_WIN; i++) {
                        struct swin *cand = &g_wins[i];
                        if (!cand->used || !cand->onscreen || cand->closed_by_wm ||
                            cand->menubar_extra || cand->level >= 20 || cand->conn != cur->conn ||
                            cand == cur)
                            continue;
                        if (next_w == NULL || cand->z_order < next_w->z_order)
                            next_w = cand;
                    }
                    if (next_w != NULL) {
                        uint32_t old_fw = g_focused_wid;
                        next_w->z_order = ++g_next_z;
                        g_focused_wid = next_w->wid;
                        sls_pointer_note_focus_locked();
                        wm_note_focus_key_locked(next_w);
                        mark_win_dirty_locked(next_w);
                        mark_focus_transition_locked(old_fw, g_focused_wid);
                        wake_conn = next_w->conn;
                        dirty = 1;
                        consumed = 1;
                    }
                }
            } else if (active_shield == NULL && cmd_held && usage == 0x10 && down != 0 &&
                       !g_switcher.active) {
                /* Cmd+M: minimize focused window */
                struct swin *cur = g_focused_wid ? swin_find(g_focused_wid) : NULL;
                if (cur != NULL && cur->onscreen && !cur->menubar_extra && cur->level < 20) {
                    uint32_t old_fw = g_focused_wid;
                    uint32_t dw = 0, dh = 0;
                    ca_render_server_get_display_size(&dw, &dh);
                    start_minimize_anim_locked(cur, dw, dh);
                    mark_win_dirty_locked(cur);
                    cur->onscreen = 0;
                    cur->minimized = 1;
                    if (g_resize_wid == cur->wid) {
                        cur->live_resizing = 0;
                        cur->resize_blit_latched = 0;
                    }
                    wm_clear_window_pointer_state_locked(cur->wid);
                    wm_recompute_focus_locked();
                    mark_focus_transition_locked(old_fw, g_focused_wid);
                    dirty = 1;
                    consumed = 1;
                }
            } else if (active_shield == NULL && cmd_held && usage == 0x0B && down != 0 &&
                       !g_switcher.active) {
                /* Cmd+H: hide all windows of focused app */
                struct swin *cur = g_focused_wid ? swin_find(g_focused_wid) : NULL;
                if (cur != NULL && cur->conn != NULL) {
                    uint32_t old_fw = g_focused_wid;
                    struct sconn *hc = cur->conn;
                    for (int i = 0; i < MAX_WIN; i++) {
                        if (g_wins[i].used && g_wins[i].onscreen && g_wins[i].conn == hc &&
                            !g_wins[i].menubar_extra && g_wins[i].level < 20) {
                            mark_win_dirty_locked(&g_wins[i]);
                            g_wins[i].onscreen = 0;
                            if (g_resize_wid == g_wins[i].wid) {
                                g_wins[i].live_resizing = 0;
                                g_wins[i].resize_blit_latched = 0;
                            }
                            wm_clear_window_pointer_state_locked(g_wins[i].wid);
                        }
                    }
                    wm_recompute_focus_locked();
                    mark_focus_transition_locked(old_fw, g_focused_wid);
                    dirty = 1;
                    consumed = 1;
                }
            }
            break;
        }

        fwid = g_focused_wid;
        if (!consumed) {
            if (active_shield != NULL) {
                fwid = active_shield->wid;
                focus_conn = active_shield->conn;
            } else if (g_modal_grab.active && g_modal_grab_conn != NULL &&
                       !g_modal_grab_conn->dead) {
                fwid = g_modal_grab.wid;
                focus_conn = g_modal_grab_conn;
            } else if (fwid != 0) {
                struct swin *fw = swin_find(fwid);
                if (fw != NULL)
                    focus_conn = fw->conn;
            }
        }
        if (track_winlist) {
            wm_winlist_snapshot_locked(&wl_after);
            pub_winlist = sls_winlist_snapshot_changed(&wl_before, &wl_after);
        }
        int pub_focus = sls_focus_notify_needed_locked();
        int pub_shield = sls_shield_notify_needed_locked();
        pthread_mutex_unlock(&g_wlock);
        if (pub_focus)
            sls_focus_notify_publish();
        if (pub_shield)
            sls_shield_notify_publish();
        if (pub_winlist)
            sls_window_list_notify_publish();
        if (trigger_lock)
            (void)notify_post("org.edenos.loginwindow.lockScreen");
        if (trigger_screenshot)
            (void)notify_post("org.edenos.screenshot.capture");
        if (beacon_action == 1) {
            (void)notify_post("org.edenos.beacon.toggle");
        } else if (beacon_action == 2) {
            static const char kBeaconBin[] =
                "/System/Applications/Beacon.app/Contents/MacOS/Beacon";
            char *const argv_beacon[] = {(char *)kBeaconBin, NULL};
            posix_spawnattr_t attr;
            pid_t spawned_pid = 0;
            int spawn_rc = -1;
            if (posix_spawnattr_init(&attr) == 0) {
                sigset_t sigdef;
                sigemptyset(&sigdef);
                sigaddset(&sigdef, SIGCHLD);
                sigaddset(&sigdef, SIGPIPE);
                sigaddset(&sigdef, SIGHUP);
                (void)posix_spawnattr_setsigdefault(&attr, &sigdef);
                (void)posix_spawnattr_setpgroup(&attr, 0);
                (void)posix_spawnattr_setflags(&attr,
                                               POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETPGROUP);
                spawn_rc = posix_spawn(&spawned_pid, kBeaconBin, NULL, &attr, argv_beacon, environ);
                posix_spawnattr_destroy(&attr);
            } else {
                spawn_rc = posix_spawn(&spawned_pid, kBeaconBin, NULL, NULL, argv_beacon, environ);
            }
            pthread_mutex_lock(&g_wlock);
            if (spawn_rc == 0 && spawned_pid > 0) {
                g_beacon_spawn_pid = spawned_pid;
            } else {
                g_beacon_last_spawn_ns = 0;
            }
            pthread_mutex_unlock(&g_wlock);
            if (spawn_rc == 0) {
                fprintf(stderr, "W7SKY wm cmd-space beacon launch pid=%d\n", (int)spawned_pid);
            } else {
                fprintf(stderr, "W7SKY wm cmd-space beacon launch failed rc=%d (%s)\n", spawn_rc,
                        strerror(spawn_rc));
            }
        }
        if (dirty)
            ca_damage_notify();
        if ((down || consumed) && sky_log_input_events_enabled()) {
            fprintf(stderr, "W7SKY key focus_wid=%u usage=0x%lx down=%ld consumed=%d\n", fwid,
                    (unsigned long)usage, (long)down, consumed);
        }
        if (!consumed)
            deliver_event_target(focus_conn);
        else if (wake_conn != NULL)
            deliver_event_target(wake_conn);
        return;
    }

    if (type == kIOHIDEventTypeScroll) {
        pthread_mutex_lock(&g_wlock);
        struct swin *active_shield = wm_active_shield_locked();
        uint32_t target_wid = 0u;
        struct sconn *target_conn = NULL;
        if (active_shield == NULL && g_modal_grab.active && g_modal_grab_conn != NULL &&
            !g_modal_grab_conn->dead) {
            uint32_t hit_owner_wid = 0u;
            if (wm_modal_grab_point_in_owner_locked(g_cursor_x, g_cursor_y, g_modal_grab_conn,
                                                    g_modal_grab.wid, g_modal_grab.flags,
                                                    &hit_owner_wid)) {
                target_wid = hit_owner_wid ? hit_owner_wid : g_modal_grab.wid;
                target_conn = g_modal_grab_conn;
            }
        } else {
            int32_t mb_h = ca_render_server_get_menubar_height();
            struct swin *hit =
                (g_cursor_y >= mb_h) ? wm_hit_test_locked(g_cursor_x, g_cursor_y, NULL) : NULL;
            struct swin *fw = g_focused_wid ? swin_find(g_focused_wid) : NULL;
            int shield_blocked = 0;
            target_wid = sls_select_scroll_target_wid(
                active_shield ? active_shield->wid : 0u, hit ? hit->wid : 0u,
                hit ? hit->onscreen : 0, hit ? hit->minimized : 0, hit ? hit->closed_by_wm : 0,
                fw ? fw->wid : 0u, fw ? fw->onscreen : 0, fw ? fw->minimized : 0,
                fw ? fw->closed_by_wm : 0, &shield_blocked);
            if (shield_blocked)
                g_shield_blocked_events++;
            struct swin *tw = target_wid ? swin_find(target_wid) : NULL;
            target_conn = tw ? tw->conn : NULL;
        }
        int seq = 0;
        int delivered = (target_conn != NULL) ? deliver_event_locked(target_conn, 0, &seq) : 0;
        pthread_mutex_unlock(&g_wlock);
        if (sky_log_input_events_enabled()) {
            fprintf(stderr, "W7SKY scroll target_wid=%u seq=%d delivered=%d\n", target_wid, seq,
                    delivered);
        }
        return;
    }

    deliver_event_target(NULL);
}

static IONotificationPortRef g_hid_notify_port = NULL;
static io_iterator_t g_hid_term_iter = IO_OBJECT_NULL;

static void hid_service_terminated_cb(void *refcon, io_iterator_t iterator) {
    (void)refcon;
    io_service_t service;
    while ((service = IOIteratorNext(iterator)) != IO_OBJECT_NULL) {
        uint64_t reg = 0;
        if (IORegistryEntryGetRegistryEntryID(service, &reg) == KERN_SUCCESS && reg != 0)
            sls_input_remove_sender(reg);
        IOObjectRelease(service);
    }
}

static void hid_setup_termination_notify(void) {
    g_hid_notify_port = IONotificationPortCreate(kIOMasterPortDefault);
    if (g_hid_notify_port == NULL)
        return;
    CFRunLoopSourceRef src = IONotificationPortGetRunLoopSource(g_hid_notify_port);
    if (src != NULL)
        CFRunLoopAddSource(CFRunLoopGetCurrent(), src, kCFRunLoopDefaultMode);
    CFMutableDictionaryRef match = IOServiceMatching("IOHIDEventService");
    if (match == NULL)
        return;
    if (IOServiceAddMatchingNotification(g_hid_notify_port, kIOTerminatedNotification, match,
                                         hid_service_terminated_cb, NULL,
                                         &g_hid_term_iter) == KERN_SUCCESS) {
        hid_service_terminated_cb(NULL, g_hid_term_iter);
    }
}

static void *hid_thread_main(void *arg) {
    (void)arg;
    IOHIDEventSystemClientRef client = NULL;
    for (int attempt = 0; attempt < 40 && client == NULL; attempt++) {
        client = IOHIDEventSystemClientCreateSimpleClient(kCFAllocatorDefault);
        if (client == NULL)
            usleep(200000);
    }
    if (client == NULL) {
        fprintf(stderr, "W7SKY [EDEN-UNIMPL] no IOHIDEventSystemClient; "
                        "input events are not delivered\n");
        fflush(stderr);
        return NULL;
    }
    g_hid_client = client;
    refresh_hid_senders(client);
    IOHIDEventSystemClientRegisterEventCallback(client, hid_event_cb, NULL, NULL);
    IOHIDEventSystemClientScheduleWithRunLoop(client, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    hid_setup_termination_notify();
    fprintf(stderr, "W7SKY input client ready tablets=%d mice=%d\n", g_tablet_sender_count,
            g_mouse_sender_count);
    fflush(stderr);
    CFRunLoopRun();
    return NULL;
}

static void spawn_hid_thread(void) {
    pthread_t th;
    if (pthread_create(&th, NULL, hid_thread_main, NULL) == 0)
        pthread_detach(th);
}

static const uint8_t *space_ool1(const mach_msg_header_t *h, uint32_t *size) {
    const uint8_t *msg = (const uint8_t *)h;
    uint64_t addr = 0;
    uint32_t sz = 0;
    if (h->msgh_size >= 0x30u) {
        memcpy(&addr, msg + 0x1c, 8);
        memcpy(&sz, msg + 0x28, 4);
    }
    if (size != NULL)
        *size = sz;
    return addr != 0 ? (const uint8_t *)(uintptr_t)addr : NULL;
}

static const uint8_t *space_ool2(const mach_msg_header_t *h, uint32_t *size) {
    const uint8_t *msg = (const uint8_t *)h;
    uint64_t addr = 0;
    uint32_t sz = 0;
    if (h->msgh_size >= 0x3cu) {
        memcpy(&addr, msg + 0x2c, 8);
        memcpy(&sz, msg + 0x38, 4);
    }
    if (size != NULL)
        *size = sz;
    return addr != 0 ? (const uint8_t *)(uintptr_t)addr : NULL;
}

static int space_win_exists_cb(void *ctx, uint32_t wid) {
    (void)ctx;
    return swin_find(wid) != NULL;
}

static void space_send_plain(mach_port_t reply_port, int req_id, const uint8_t *m, uint32_t total) {
    uint8_t buf[0x100];
    if (total > sizeof(buf) || total < 0x18u)
        return;
    memset(buf, 0, total);
    memcpy(buf + 0x18, m + 0x18, total - 0x18u);
    mach_msg_header_t *rh = (mach_msg_header_t *)buf;
    rh->msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0, 0, 0);
    rh->msgh_size = total;
    rh->msgh_remote_port = reply_port;
    rh->msgh_local_port = MACH_PORT_NULL;
    rh->msgh_reserved = 0;
    rh->msgh_id = req_id + 100;
    (void)ca_send_mach_reply(rh, total, "W6SKY");
}

static void space_send_ool(mach_port_t reply_port, int req_id, const uint8_t *m, uint32_t total,
                           const uint8_t *data, uint32_t len) {
    uint8_t buf[0x100];
    if (total > sizeof(buf) || total < 0x38u)
        return;
    vm_address_t addr = 0;
    vm_size_t alloc = 0;
    if (len != 0) {
        if (data == NULL) {
            reply_retcode(reply_port, req_id, 1000);
            return;
        }
        alloc = (vm_size_t)round_page(len);
        if (vm_allocate(mach_task_self(), &addr, alloc, VM_FLAGS_ANYWHERE) != KERN_SUCCESS) {
            reply_retcode(reply_port, req_id, 1000);
            return;
        }
        memcpy((void *)(uintptr_t)addr, data, len);
    }
    memset(buf, 0, total);
    memcpy(buf + 0x18, m + 0x18, total - 0x18u);
    mach_msg_header_t *rh = (mach_msg_header_t *)buf;
    rh->msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0, 0, MACH_MSGH_BITS_COMPLEX);
    rh->msgh_size = total;
    rh->msgh_remote_port = reply_port;
    rh->msgh_local_port = MACH_PORT_NULL;
    rh->msgh_reserved = 0;
    rh->msgh_id = req_id + 100;
    if (len != 0) {
        mach_msg_ool_descriptor_t *d = (mach_msg_ool_descriptor_t *)(buf + 0x1c);
        d->address = (void *)(uintptr_t)addr;
        d->deallocate = 0;
        d->copy = MACH_MSG_VIRTUAL_COPY;
        d->pad1 = 0;
        d->type = MACH_MSG_OOL_DESCRIPTOR;
        d->size = len;
    } else {
        buf[0x24] = 1;
        buf[0x25] = 1;
        buf[0x27] = 1;
    }
    (void)ca_send_mach_reply(rh, total, "W6SKY");
    if (addr != 0)
        vm_deallocate(mach_task_self(), addr, alloc);
}

static void space_reply_u64(mach_port_t reply_port, int req_id, int32_t ret, uint64_t value) {
    uint8_t body[20];
    sl_space_fill_u64_reply(body, ret, value);
    send_simple(reply_port, 0, req_id, 0, (uint32_t *)body, 5, 0x2cu);
}

static void handle_space_create(mach_port_t reply_port, mach_msg_header_t *h, struct sconn *conn) {
    const uint8_t *msg = (const uint8_t *)h;
    uint32_t type = 0, osz = 0;
    int err = sl_space_create_parse(msg, h->msgh_bits, h->msgh_size, &type, &osz);
    int32_t out = err;
    if (out == 0) {
        uint32_t have = 0;
        (void)space_ool1(h, &have);
        if (have != osz)
            out = SL_SPACE_ERR_BAD_ARGS;
    }
    uint64_t id = 0;
    if (out == 0) {
        uint32_t owner = conn != NULL ? conn->owner_id : 0u;
        pthread_mutex_lock(&g_wlock);
        out = sl_space_create(&g_spaces, type, owner, &id);
        pthread_mutex_unlock(&g_wlock);
    }
    space_reply_u64(reply_port, 30328, out, out == 0 ? id : 0);
}

static void handle_space_destroy(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 30329, err);
        return;
    }
    uint64_t id = sl_space_rd64((const uint8_t *)h + 0x20);
    pthread_mutex_lock(&g_wlock);
    int ret = sl_space_destroy(&g_spaces, id);
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 30329, ret);
}

static void handle_space_set_name(mach_port_t reply_port, mach_msg_header_t *h) {
    uint64_t id = 0;
    const uint8_t *name = NULL;
    uint32_t n = 0;
    int32_t err =
        sl_space_set_name_parse((const uint8_t *)h, h->msgh_bits, h->msgh_size, &id, &name, &n);
    if (err == 0) {
        pthread_mutex_lock(&g_wlock);
        (void)sl_space_set_name(&g_spaces, id, name, n);
        pthread_mutex_unlock(&g_wlock);
    }
    reply_retcode(reply_port, 30334, err);
}

static void handle_space_with_name(mach_port_t reply_port, mach_msg_header_t *h) {
    uint32_t osz = 0;
    const uint8_t *ool = space_ool1(h, &osz);
    char name[SL_SPACE_NAME_MAX];
    int32_t err =
        sl_space_with_name_parse((const uint8_t *)h, h->msgh_bits, h->msgh_size, ool, osz, name);
    uint64_t found = 0;
    if (err == 0) {
        pthread_mutex_lock(&g_wlock);
        found = sl_space_with_name(&g_spaces, name);
        pthread_mutex_unlock(&g_wlock);
    }
    if (err != 0)
        reply_retcode(reply_port, 30349, err);
    else
        space_reply_u64(reply_port, 30349, 0, found);
}

static void handle_space_copy_name(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 30333, err);
        return;
    }
    uint64_t id = sl_space_rd64((const uint8_t *)h + 0x20);
    char name[SL_SPACE_NAME_MAX];
    pthread_mutex_lock(&g_wlock);
    int i = sl_space_find(&g_spaces, id);
    if (i >= 0)
        memcpy(name, g_spaces.spaces[i].name, sizeof(name));
    pthread_mutex_unlock(&g_wlock);
    if (i < 0) {
        reply_retcode(reply_port, 30333, SL_SPACE_ERR_UNKNOWN);
        return;
    }
    uint32_t n = (uint32_t)strlen(name) + 1u;
    uint32_t total = ((n + 3u) & ~3u) + 0x2cu;
    uint8_t m[0x200];
    memset(m, 0, sizeof(m));
    sl_space_wr32(m + 0x18, 0u);
    sl_space_wr32(m + 0x1c, 1u);
    sl_space_wr32(m + 0x28, n);
    memcpy(m + 0x2c, name, n);
    space_send_plain(reply_port, 30333, m, total);
}

static void handle_space_get_type(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 30335, err);
        return;
    }
    uint64_t id = sl_space_rd64((const uint8_t *)h + 0x20);
    pthread_mutex_lock(&g_wlock);
    int i = sl_space_find(&g_spaces, id);
    uint32_t type = i >= 0 ? g_spaces.spaces[i].type : 0;
    pthread_mutex_unlock(&g_wlock);
    if (i < 0)
        reply_retcode(reply_port, 30335, SL_SPACE_ERR_UNKNOWN);
    else
        reply_value_body(reply_port, 30335, 0, type);
}

static void handle_space_set_values(mach_port_t reply_port, mach_msg_header_t *h) {
    uint32_t osz = 0, have = 0;
    const uint8_t *ool = space_ool1(h, &have);
    uint64_t id = 0;
    int32_t err = sl_space_wire_id_ool_parse((const uint8_t *)h, h->msgh_bits, h->msgh_size, 0x40u,
                                             0x34, 0x3c, &id, &osz);
    if (err == 0 && have != osz)
        err = SL_SPACE_ERR_BAD_ARGS;
    if (err == 0) {
        pthread_mutex_lock(&g_wlock);
        err = sl_space_set_values(&g_spaces, id, ool, osz);
        pthread_mutex_unlock(&g_wlock);
    }
    reply_retcode(reply_port, 30331, err);
}

static void handle_space_copy_values(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 30330, err);
        return;
    }
    uint64_t id = sl_space_rd64((const uint8_t *)h + 0x20);
    uint8_t *blob = NULL;
    uint32_t len = 0;
    pthread_mutex_lock(&g_wlock);
    int ret = sl_space_copy_values(&g_spaces, id, &blob, &len);
    pthread_mutex_unlock(&g_wlock);
    if (ret != 0) {
        reply_retcode(reply_port, 30330, ret);
        return;
    }
    uint8_t m[0x38];
    memset(m, 0, sizeof(m));
    sl_space_wr32(m + 0x18, 1u);
    m[0x24] = 1;
    m[0x25] = 1;
    m[0x27] = 1;
    sl_space_wr32(m + 0x28, len);
    m[0x2c] = 0;
    m[0x2d] = 1;
    sl_space_wr32(m + 0x34, len);
    space_send_ool(reply_port, 30330, m, sizeof(m), blob, len);
    free(blob);
}

static void handle_space_remove_values_for_keys(mach_port_t reply_port, mach_msg_header_t *h) {
    uint32_t osz = 0, have = 0;
    const uint8_t *ool = space_ool1(h, &have);
    uint64_t id = 0;
    int32_t err = sl_space_wire_id_ool_parse((const uint8_t *)h, h->msgh_bits, h->msgh_size, 0x40u,
                                             0x34, 0x3c, &id, &osz);
    if (err == 0 && have != osz)
        err = SL_SPACE_ERR_BAD_ARGS;
    if (err == 0) {
        pthread_mutex_lock(&g_wlock);
        err = sl_space_remove_values_for_keys(&g_spaces, id, ool, osz);
        pthread_mutex_unlock(&g_wlock);
    }
    reply_retcode(reply_port, 30332, err);
}

static void handle_space_set_owners(mach_port_t reply_port, mach_msg_header_t *h) {
    uint32_t osz = 0, have = 0, count = 0;
    const uint8_t *ool = space_ool1(h, &have);
    uint64_t id = 0;
    int32_t err = sl_space_set_owners_parse((const uint8_t *)h, h->msgh_bits, h->msgh_size, &id,
                                            &count, &osz);
    if (err == 0 && have != osz)
        err = SL_SPACE_ERR_BAD_ARGS;
    if (err == 0) {
        pthread_mutex_lock(&g_wlock);
        err = sl_space_set_owners(&g_spaces, id, ool, count);
        pthread_mutex_unlock(&g_wlock);
    }
    reply_retcode(reply_port, 30340, err);
}

static void handle_space_remove_owner(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x2cu);
    if (err != 0) {
        reply_retcode(reply_port, 30342, err);
        return;
    }
    uint64_t id = sl_space_rd64((const uint8_t *)h + 0x20);
    uint32_t owner = sl_space_rd32((const uint8_t *)h + 0x28);
    pthread_mutex_lock(&g_wlock);
    err = sl_space_remove_owner(&g_spaces, id, owner);
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 30342, err);
}

static void handle_space_copy_owners(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 30339, err);
        return;
    }
    uint64_t id = sl_space_rd64((const uint8_t *)h + 0x20);
    uint8_t data[4 * SL_SPACE_OWNER_MAX];
    uint32_t len = 0;
    pthread_mutex_lock(&g_wlock);
    err = sl_space_copy_owners(&g_spaces, id, data, sizeof(data), &len);
    pthread_mutex_unlock(&g_wlock);
    if (err != 0) {
        reply_retcode(reply_port, 30339, err);
        return;
    }
    uint8_t m[0x38];
    memset(m, 0, sizeof(m));
    sl_space_wr32(m + 0x18, 1u);
    m[0x24] = 1;
    m[0x25] = 1;
    m[0x27] = 1;
    sl_space_wr32(m + 0x28, len);
    m[0x2c] = 0;
    m[0x2d] = 1;
    sl_space_wr32(m + 0x34, len);
    space_send_ool(reply_port, 30339, m, sizeof(m), data, len);
}

static void handle_space_set_shape(mach_port_t reply_port, mach_msg_header_t *h) {
    uint32_t osz = 0, have = 0;
    const uint8_t *ool = space_ool1(h, &have);
    uint64_t id = 0;
    int32_t err = sl_space_wire_id_ool_parse((const uint8_t *)h, h->msgh_bits, h->msgh_size, 0x40u,
                                             0x34, 0x3c, &id, &osz);
    if (err == 0 && have != osz)
        err = SL_SPACE_ERR_BAD_ARGS;
    if (err == 0) {
        pthread_mutex_lock(&g_wlock);
        err = sl_space_set_shape(&g_spaces, id, ool, osz);
        pthread_mutex_unlock(&g_wlock);
    }
    reply_retcode(reply_port, 30344, err);
}

static void handle_space_copy_shape(mach_port_t reply_port, mach_msg_header_t *h, int managed) {
    int req_id = managed ? 30362 : 30343;
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, req_id, err);
        return;
    }
    uint64_t id = sl_space_rd64((const uint8_t *)h + 0x20);
    uint32_t dw = 0, dh = 0;
    ca_render_server_get_display_size(&dw, &dh);
    uint8_t data[128];
    uint32_t len = 0;
    pthread_mutex_lock(&g_wlock);
    err = sl_space_copy_shape(&g_spaces, id, managed, (int32_t)dw, (int32_t)dh, data, sizeof(data),
                              &len);
    pthread_mutex_unlock(&g_wlock);
    if (err != 0) {
        reply_retcode(reply_port, req_id, err);
        return;
    }
    uint8_t m[0x38];
    memset(m, 0, sizeof(m));
    sl_space_wr32(m + 0x18, 1u);
    m[0x24] = 1;
    m[0x25] = 1;
    m[0x27] = 1;
    sl_space_wr32(m + 0x28, len);
    m[0x2c] = 0;
    m[0x2d] = 1;
    sl_space_wr32(m + 0x34, len);
    space_send_ool(reply_port, req_id, m, sizeof(m), data, len);
}

static void handle_space_copy_spaces(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x24u);
    if (err != 0) {
        reply_retcode(reply_port, 30324, err);
        return;
    }
    uint32_t mask = sl_space_rd32((const uint8_t *)h + 0x20);
    uint64_t ids[SL_SPACE_MAX];
    uint32_t n = 0;
    pthread_mutex_lock(&g_wlock);
    (void)sl_space_copy_ids(&g_spaces, mask, ids, SL_SPACE_MAX, &n);
    pthread_mutex_unlock(&g_wlock);
    uint32_t bytes = n * 8u;
    uint8_t m[0x38];
    memset(m, 0, sizeof(m));
    sl_space_wr32(m + 0x18, 1u);
    m[0x24] = 1;
    m[0x25] = 1;
    m[0x27] = 1;
    sl_space_wr32(m + 0x28, bytes);
    m[0x2c] = 0;
    m[0x2d] = 1;
    sl_space_wr32(m + 0x34, n);
    space_send_ool(reply_port, 30324, m, sizeof(m), (const uint8_t *)ids, bytes);
}

static void handle_space_copy_managed_display_spaces(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x18u);
    if (err != 0) {
        reply_retcode(reply_port, 30356, err);
        return;
    }
    uint8_t *blob = NULL;
    uint32_t len = 0;
    pthread_mutex_lock(&g_wlock);
    err = sl_space_copy_managed_display_spaces(&g_spaces, &blob, &len);
    pthread_mutex_unlock(&g_wlock);
    if (err != 0) {
        reply_retcode(reply_port, 30356, err);
        return;
    }
    uint8_t m[0x38];
    memset(m, 0, sizeof(m));
    sl_space_wr32(m + 0x18, 1u);
    m[0x24] = 1;
    m[0x25] = 1;
    m[0x27] = 1;
    sl_space_wr32(m + 0x28, len);
    m[0x2c] = 0;
    m[0x2d] = 1;
    sl_space_wr32(m + 0x34, len);
    space_send_ool(reply_port, 30356, m, sizeof(m), blob, len);
    free(blob);
}

static void handle_space_copy_session_space_state(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x18u);
    if (err != 0) {
        reply_retcode(reply_port, 30553, err);
        return;
    }
    uint8_t rec[0x14];
    uint32_t count = 0;
    uint64_t seed = 1;
    pthread_mutex_lock(&g_wlock);
    sl_space_session_state_record(rec, seed, &count);
    pthread_mutex_unlock(&g_wlock);
    uint8_t m[0x40];
    memset(m, 0, sizeof(m));
    sl_space_wr32(m + 0x18, 1u);
    m[0x24] = 1;
    m[0x25] = 1;
    m[0x27] = 1;
    sl_space_wr32(m + 0x28, sizeof(rec));
    m[0x2c] = 0;
    m[0x2d] = 1;
    memcpy(m + 0x34, &seed, 8);
    sl_space_wr32(m + 0x3c, count);
    space_send_ool(reply_port, 30553, m, sizeof(m), rec, sizeof(rec));
}

static void handle_space_get_absolute_level(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 30347, err);
        return;
    }
    uint64_t id = sl_space_rd64((const uint8_t *)h + 0x20);
    pthread_mutex_lock(&g_wlock);
    int ret = sl_space_get_absolute_level(&g_spaces, id);
    pthread_mutex_unlock(&g_wlock);
    if (ret != 0)
        reply_retcode(reply_port, 30347, ret);
    else
        reply_value_body(reply_port, 30347, 0, 0);
}

static void handle_space_get_transform(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 30345, err);
        return;
    }
    uint64_t id = sl_space_rd64((const uint8_t *)h + 0x20);
    uint8_t m[0x40];
    pthread_mutex_lock(&g_wlock);
    int i = sl_space_find(&g_spaces, id);
    if (i >= 0)
        sl_space_get_transform(&g_spaces, id, m);
    pthread_mutex_unlock(&g_wlock);
    if (i < 0) {
        reply_retcode(reply_port, 30345, SL_SPACE_ERR_UNKNOWN);
        return;
    }
    space_send_plain(reply_port, 30345, m, sizeof(m));
}

static void handle_space_set_alpha(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x2cu);
    if (err != 0) {
        reply_retcode(reply_port, 30443, err);
        return;
    }
    uint64_t id = sl_space_rd64((const uint8_t *)h + 0x20);
    float alpha = 0.0f;
    memcpy(&alpha, (const uint8_t *)h + 0x28, 4);
    pthread_mutex_lock(&g_wlock);
    err = sl_space_set_alpha(&g_spaces, id, alpha);
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 30443, err);
}

static void handle_space_get_alpha(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 30442, err);
        return;
    }
    uint64_t id = sl_space_rd64((const uint8_t *)h + 0x20);
    float alpha = 0.0f;
    pthread_mutex_lock(&g_wlock);
    err = sl_space_get_alpha(&g_spaces, id, &alpha);
    pthread_mutex_unlock(&g_wlock);
    if (err != 0) {
        reply_retcode(reply_port, 30442, err);
        return;
    }
    uint32_t bits = 0;
    memcpy(&bits, &alpha, 4);
    reply_value_body(reply_port, 30442, 0, bits);
}

static void handle_space_is_menubar_visible(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 30292, err);
        return;
    }
    uint64_t id = sl_space_rd64((const uint8_t *)h + 0x20);
    pthread_mutex_lock(&g_wlock);
    int shown = sl_space_is_menubar_visible(&g_spaces, id);
    pthread_mutex_unlock(&g_wlock);
    reply_value_body(reply_port, 30292, 0, (uint32_t)shown);
}

static void handle_space_managed_set_current(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x38u);
    if (err != 0) {
        reply_retcode(reply_port, 30359, err);
        return;
    }
    const uint8_t *msg = (const uint8_t *)h;
    uint64_t id = sl_space_rd64(msg + 0x30);
    pthread_mutex_lock(&g_wlock);
    (void)sl_space_display_set_current(&g_spaces, msg + 0x20, id);
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 30359, 0);
}

static void handle_space_display_allows_window(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x34u);
    if (err != 0) {
        reply_retcode(reply_port, 30373, err);
        return;
    }
    const uint8_t *msg = (const uint8_t *)h;
    uint32_t wid = sl_space_rd32(msg + 0x30);
    uint8_t uuid[16];
    memcpy(uuid, msg + 0x20, 16);
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(wid);
    int result = 0;
    if (s == NULL) {
        result = 1001;
    } else {
        uint64_t sid = sl_space_of_window(&g_spaces, wid);
        result = sl_space_display_allows_window(&g_spaces, uuid, sid);
    }
    pthread_mutex_unlock(&g_wlock);
    if (result >= 1000)
        reply_retcode(reply_port, 30373, result);
    else
        reply_value_body(reply_port, 30373, 0, (uint32_t)result);
}

static void handle_space_process_assign(mach_port_t reply_port, mach_msg_header_t *h, int all) {
    int req_id = all ? 30353 : 30352;
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, all ? 0x24u : 0x2cu);
    reply_retcode(reply_port, req_id, err);
}

static void handle_space_revealed_menubar(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 30368, err);
        return;
    }
    uint64_t id = sl_space_rd64((const uint8_t *)h + 0x20);
    uint32_t dw = 0, dh = 0;
    ca_render_server_get_display_size(&dw, &dh);
    double bounds[4];
    pthread_mutex_lock(&g_wlock);
    sl_space_revealed_menubar_bounds(&g_spaces, id, (int32_t)dw, bounds);
    pthread_mutex_unlock(&g_wlock);
    uint8_t m[0x44];
    memset(m, 0, sizeof(m));
    sl_space_wr32(m + 0x18, 0u);
    sl_space_wr32(m + 0x1c, 1u);
    memcpy(m + 0x24, bounds, sizeof(bounds));
    space_send_plain(reply_port, 30368, m, sizeof(m));
}

static void handle_space_get_menubar(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x18u);
    if (err != 0) {
        reply_retcode(reply_port, 30295, err);
        return;
    }
    uint32_t dw = 0, dh = 0;
    ca_render_server_get_display_size(&dw, &dh);
    double bounds[4];
    float alpha = 0.0f, extra = 0.0f;
    uint8_t hidden = 0;
    uint32_t flags = 0;
    pthread_mutex_lock(&g_wlock);
    sl_space_get_menubar(&g_spaces, (int32_t)dw, bounds, &alpha, &hidden, &flags, &extra);
    pthread_mutex_unlock(&g_wlock);
    uint8_t m[0x54];
    memset(m, 0, sizeof(m));
    sl_space_wr32(m + 0x18, 0u);
    sl_space_wr32(m + 0x1c, 1u);
    memcpy(m + 0x24, bounds, sizeof(bounds));
    memcpy(m + 0x44, &alpha, 4);
    m[0x48] = hidden;
    sl_space_wr32(m + 0x4c, flags);
    memcpy(m + 0x50, &extra, 4);
    space_send_plain(reply_port, 30295, m, sizeof(m));
}

static void handle_space_permitted_resize(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x38u);
    if (err != 0) {
        reply_retcode(reply_port, 30427, err);
        return;
    }
    space_reply_u64(reply_port, 30427, 0, 0);
}

static void handle_space_menubar_visibility_override(mach_port_t reply_port, mach_msg_header_t *h) {
    const uint8_t *msg = (const uint8_t *)h;
    uint32_t size = h->msgh_size;
    if (sl_wire_is_complex(h->msgh_bits) || size < 0x28u || size > 0xa8u) {
        reply_retcode(reply_port, 30497, SL_SPACE_ERR_BAD_ARGS);
        return;
    }
    uint32_t n = sl_space_rd32(msg + 0x24);
    if (n > 0x80u || size != ((n + 3u) & ~3u) + 0x28u) {
        reply_retcode(reply_port, 30497, SL_SPACE_ERR_BAD_ARGS);
        return;
    }
    uint8_t m[0x28];
    memset(m, 0, sizeof(m));
    sl_space_wr32(m + 0x18, 0u);
    sl_space_wr32(m + 0x1c, 1u);
    space_send_plain(reply_port, 30497, m, sizeof(m));
}

static void handle_space_copy_display_for_space(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 30372, err);
        return;
    }
    uint64_t id = sl_space_rd64((const uint8_t *)h + 0x20);
    pthread_mutex_lock(&g_wlock);
    int i = sl_space_find(&g_spaces, id);
    pthread_mutex_unlock(&g_wlock);
    if (i < 0) {
        reply_retcode(reply_port, 30372, SL_SPACE_ERR_ILLEGAL_ARG);
        return;
    }
    uint8_t m[0x34];
    memset(m, 0, sizeof(m));
    sl_space_wr32(m + 0x18, 0u);
    sl_space_wr32(m + 0x1c, 1u);
    memcpy(m + 0x24, sl_space_display_uuid(), 16);
    space_send_plain(reply_port, 30372, m, sizeof(m));
}

static void handle_space_get_rect(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    if (err != 0) {
        reply_retcode(reply_port, 30412, err);
        return;
    }
    uint64_t id = sl_space_rd64((const uint8_t *)h + 0x20);
    pthread_mutex_lock(&g_wlock);
    int i = sl_space_find(&g_spaces, id);
    pthread_mutex_unlock(&g_wlock);
    if (i < 0) {
        reply_retcode(reply_port, 30412, SL_SPACE_ERR_FAILURE);
        return;
    }
    uint32_t dw = 0, dh = 0;
    ca_render_server_get_display_size(&dw, &dh);
    double w = (double)dw, hh = (double)dh;
    uint8_t m[0x44];
    memset(m, 0, sizeof(m));
    sl_space_wr32(m + 0x18, 0u);
    sl_space_wr32(m + 0x1c, 1u);
    memcpy(m + 0x34, &w, 8);
    memcpy(m + 0x3c, &hh, 8);
    space_send_plain(reply_port, 30412, m, sizeof(m));
}

static void handle_space_show_hide(mach_port_t reply_port, mach_msg_header_t *h, int shown) {
    int req_id = shown ? 30322 : 30323;
    uint32_t count = 0, osz = 0;
    const uint8_t *ool = space_ool1(h, &osz);
    int32_t err = sl_space_show_parse((const uint8_t *)h, h->msgh_bits, h->msgh_size, &count, NULL);
    if (err == 0 && (osz != count * 8u || (count != 0 && ool == NULL)))
        err = SL_SPACE_ERR_BAD_ARGS;
    if (err == 0) {
        pthread_mutex_lock(&g_wlock);
        sl_space_hide_show_list(&g_spaces, ool, count, shown);
        pthread_mutex_unlock(&g_wlock);
    }
    reply_retcode(reply_port, req_id, err);
}

static void handle_space_add_remove_windows(mach_port_t reply_port, mach_msg_header_t *h, int add) {
    int req_id = add ? 30319 : 30320;
    uint32_t s1 = 0, s2 = 0;
    int32_t err = sl_space_pair_ool_parse((const uint8_t *)h, h->msgh_bits, h->msgh_size, &s1, &s2);
    uint32_t have1 = 0, have2 = 0;
    const uint8_t *p1 = space_ool1(h, &have1);
    const uint8_t *p2 = space_ool2(h, &have2);
    if (err == 0 &&
        (have1 != s1 || have2 != s2 || (s1 != 0 && p1 == NULL) || (s2 != 0 && p2 == NULL)))
        err = SL_SPACE_ERR_BAD_ARGS;
    if (err == 0) {
        pthread_mutex_lock(&g_wlock);
        sl_space_add_remove_pairs(&g_spaces, add, p1, s1 / 4u, p2, s2 / 8u, NULL,
                                  space_win_exists_cb);
        pthread_mutex_unlock(&g_wlock);
    }
    reply_retcode(reply_port, req_id, err);
}

static void handle_space_will_switch(mach_port_t reply_port, mach_msg_header_t *h) {
    uint32_t count = 0, osz = 0;
    (void)space_ool1(h, &osz);
    int32_t err =
        sl_space_will_switch_parse((const uint8_t *)h, h->msgh_bits, h->msgh_size, &count);
    if (err == 0 && osz != sl_space_rd32((const uint8_t *)h + 0x28))
        err = SL_SPACE_ERR_BAD_ARGS;
    reply_retcode(reply_port, 30321, err);
}

static void handle_space_reset_menubar(mach_port_t reply_port, mach_msg_header_t *h) {
    int32_t err = sl_wire_simple_error(h->msgh_bits, h->msgh_size, 0x28u);
    reply_retcode(reply_port, 30350, err);
}

static void handle_space_move_display_index(mach_port_t reply_port, mach_msg_header_t *h) {
    uint64_t id = 0;
    uint32_t n = 0;
    int32_t err =
        sl_space_move_display_index_parse((const uint8_t *)h, h->msgh_bits, h->msgh_size, &id, &n);
    if (err == 0) {
        pthread_mutex_lock(&g_wlock);
        if (sl_space_find(&g_spaces, id) < 0)
            err = SL_SPACE_ERR_FAILURE;
        pthread_mutex_unlock(&g_wlock);
    }
    reply_retcode(reply_port, 30357, err);
}

static void handle_space_move_windows_managed(mach_port_t reply_port, mach_msg_header_t *h) {
    uint64_t id = 0;
    uint32_t count = 0, osz = 0;
    const uint8_t *ool = space_ool1(h, &osz);
    int32_t err =
        sl_space_move_windows_parse((const uint8_t *)h, h->msgh_bits, h->msgh_size, &id, &count);
    if (err == 0 && (osz < count * 4u || (count != 0 && ool == NULL)))
        err = SL_SPACE_ERR_BAD_ARGS;
    if (err == 0) {
        pthread_mutex_lock(&g_wlock);
        sl_space_move_windows(&g_spaces, id, ool, count, NULL, space_win_exists_cb);
        pthread_mutex_unlock(&g_wlock);
    }
    reply_retcode(reply_port, 30374, err);
}

static void handle_space_add_windows_one(mach_port_t reply_port, mach_msg_header_t *h) {
    uint64_t id = 0;
    uint32_t count = 0;
    int32_t err =
        sl_space_add_windows_one_parse((const uint8_t *)h, h->msgh_bits, h->msgh_size, &id, &count);
    if (err == 0) {
        const uint8_t *wins = (const uint8_t *)h + 0x2c;
        pthread_mutex_lock(&g_wlock);
        sl_space_move_windows(&g_spaces, id, wins, count, NULL, space_win_exists_cb);
        pthread_mutex_unlock(&g_wlock);
    }
    reply_retcode(reply_port, 30432, err);
}

static void dispatch(mach_msg_header_t *h, struct sconn *conn) {
    mach_port_t reply_port = h->msgh_remote_port;
    unsigned int req_bits = h->msgh_bits;
    int32_t id = h->msgh_id;
    /* On receive, msgh_remote_port is the reply port (a send-once name) or
     * MACH_PORT_NULL for a one-way message; the local bits are rewritten by
     * the kernel and do not say whether a reply is expected. */
    int wants_reply = reply_port != MACH_PORT_NULL;
    if (!wants_reply) {
        switch (id) {
        case 30006:
            handle_30006(MACH_PORT_NULL, h, conn);
            break;
        case 30025:
            break;
        case 30005:
            handle_30005(MACH_PORT_NULL, h, conn);
            break;
        case CA_MSG_CURSOR_SET:
            handle_cursor_set(h, conn);
            break;
        default:
            fprintf(stderr, "W6SKY [EDEN-UNIMPL] one-way id=%d size=%u\n", id, h->msgh_size);
            fflush(stderr);
            break;
        }
        return;
    }
    if (reply_port == MACH_PORT_NULL) {
        fprintf(stderr, "W4SKY no reply port: dropped id=%d size=%u\n", id, h->msgh_size);
        return;
    }
    static const uint32_t r40254[4] = {0, 1, 0, 0x10};
    static const uint32_t r40273[6] = {0, 1, 0, 0x4000, 0x4000, 0x8000};
    static const uint32_t r30710[3] = {0, 1, 0};
    switch (id) {
    case 40202:
        handle_40202(reply_port, req_bits, conn, h);
        break;
    case 40254:
        send_simple(reply_port, req_bits, id, 0, (uint32_t *)r40254, 4, 40);
        break;
    case 40273:
        send_simple(reply_port, req_bits, id, 0, (uint32_t *)r40273, 6, 48);
        break;
    case 40208:
        handle_40208(reply_port, req_bits);
        break;
    case 30263:
        handle_30263(reply_port, h, conn);
        break;
    case 30005:
        handle_30005(reply_port, h, conn);
        break;
    case 30006:
        handle_30006(reply_port, h, conn);
        break;
    case 30610:
        send_simple(reply_port, req_bits, id, 0, (uint32_t *)r30710, 3, 36);
        break;
    case 30242:
        handle_30242(reply_port, h, conn);
        break;
    case 30293:
        handle_30293(reply_port, h, conn);
        break;
    case 30294:
        handle_30294(reply_port, h, conn);
        break;
    case 30217:
        handle_30217(reply_port, h, conn);
        break;
    case 30218:
        handle_30218(reply_port, h);
        break;
    case 30219:
        handle_30219(reply_port, h);
        break;
    case 30283:
        handle_30283(reply_port, h, conn);
        break;
    case 30181:
        handle_30181(reply_port, h);
        break;
    case 30182:
        handle_30182(reply_port, h);
        break;
    case 30378:
        handle_30378(reply_port, h, conn);
        break;
    case 30379:
        handle_30379(reply_port, h, conn);
        break;
    case 30199:
        handle_30199(reply_port, h, conn);
        break;
    case 30200:
        handle_30200(reply_port, h, conn);
        break;
    case 30201:
        handle_30201(reply_port, h, conn);
        break;
    case 30202:
        handle_30202(reply_port, h, conn);
        break;
    case 30203:
        handle_30203(reply_port, h, conn);
        break;
    case 30209:
        handle_30209(reply_port, h, conn);
        break;
    case 30210:
        handle_30210(reply_port, h, conn);
        break;
    case 30211:
        handle_30211(reply_port, h, conn);
        break;
    case 30229:
        handle_30229(reply_port, h, conn);
        break;
    case 30230:
        handle_30230(reply_port, h, conn);
        break;
    case 32011:
        handle_32011(reply_port, h);
        break;
    case 32012:
        handle_32012(reply_port, h);
        break;
    case 32013:
        handle_32013(reply_port, h);
        break;
    case 32014:
        handle_32014(reply_port, h);
        break;
    case 32028:
        handle_tap_place(reply_port, h, conn, 0);
        break;
    case 32029:
        handle_tap_place(reply_port, h, conn, 1);
        break;
    case 32030:
        handle_32030(reply_port, h);
        break;
    case 32031:
        handle_32031(reply_port, h);
        break;
    case 32032:
        handle_32032(reply_port, h);
        break;
    case 32033:
        handle_32033(reply_port, h);
        break;
    case 32035:
        handle_32035(reply_port, h);
        break;
    case 32036:
        handle_32036(reply_port, h);
        break;
    case 32037:
        handle_32037(reply_port, h);
        break;
    case 32040:
        handle_32040(reply_port, h);
        break;
    case 30010:
        handle_30010(reply_port, h, conn);
        break;
    case 30011:
        handle_30011(reply_port, h, conn);
        break;
    case 30014:
        handle_30014(reply_port, h);
        break;
    case 30051:
        handle_30051(reply_port, h, conn);
        break;
    case 30052:
        handle_30052(reply_port, h);
        break;
    case 30063:
        handle_30063(reply_port, h);
        break;
    case 30068:
        handle_30068(reply_port, h);
        break;
    case 30070:
        handle_30070(reply_port, h, conn);
        break;
    case 30090:
        handle_30090(reply_port, h, conn);
        break;
    case 30091:
        handle_30091(reply_port, h, conn);
        break;
    case 30093:
        handle_30093(reply_port, h, conn);
        break;
    case 30097:
        handle_30097(reply_port, h, conn);
        break;
    case 30109:
        handle_30109(reply_port, h);
        break;
    case 30121:
        handle_30121(reply_port, h, conn);
        break;
    case 30136:
        handle_30136(reply_port, h, conn);
        break;
    case 30137:
        handle_30137(reply_port, h, conn);
        break;
    case 30138:
        handle_30138(reply_port, h, conn);
        break;
    case 30139:
        handle_30139(reply_port, h);
        break;
    case 30140:
        handle_30140(reply_port, h);
        break;
    case 32000:
        handle_32000(reply_port, h);
        break;
    case 32001:
        handle_32001(reply_port, h);
        break;
    case 30008:
        handle_30008(reply_port, h, conn);
        break;
    case 30124:
        handle_30124(reply_port, h);
        break;
    case 30134:
        handle_30134(reply_port, h);
        break;
    case 30135:
        handle_30135(reply_port, h);
        break;
    case 32016:
        handle_32016(reply_port, h);
        break;
    case 32017:
        handle_32017(reply_port, h);
        break;
    case 32018:
        handle_32018(reply_port, h);
        break;
    case 32019:
        handle_32019(reply_port, h);
        break;
    case 30012:
        handle_30012(reply_port, h, conn);
        break;
    case 30013:
        handle_30013(reply_port, h);
        break;
    case 30041:
        handle_30041(reply_port, h, conn);
        break;
    case 30042:
        handle_30042(reply_port, h);
        break;
    case 30060:
        handle_30060(reply_port, h);
        break;
    case 30434:
        handle_30434(reply_port, h, conn);
        break;
    case 30435:
        handle_30435(reply_port, h);
        break;
    case 30059:
        handle_30059(reply_port, h);
        break;
    case 30292:
        handle_space_is_menubar_visible(reply_port, h);
        break;
    case 30295:
        handle_space_get_menubar(reply_port, h);
        break;
    case 30319:
        handle_space_add_remove_windows(reply_port, h, 1);
        break;
    case 30320:
        handle_space_add_remove_windows(reply_port, h, 0);
        break;
    case 30321:
        handle_space_will_switch(reply_port, h);
        break;
    case 30322:
        handle_space_show_hide(reply_port, h, 1);
        break;
    case 30323:
        handle_space_show_hide(reply_port, h, 0);
        break;
    case 30324:
        handle_space_copy_spaces(reply_port, h);
        break;
    case 30328:
        handle_space_create(reply_port, h, conn);
        break;
    case 30329:
        handle_space_destroy(reply_port, h);
        break;
    case 30330:
        handle_space_copy_values(reply_port, h);
        break;
    case 30331:
        handle_space_set_values(reply_port, h);
        break;
    case 30332:
        handle_space_remove_values_for_keys(reply_port, h);
        break;
    case 30333:
        handle_space_copy_name(reply_port, h);
        break;
    case 30334:
        handle_space_set_name(reply_port, h);
        break;
    case 30335:
        handle_space_get_type(reply_port, h);
        break;
    case 30339:
        handle_space_copy_owners(reply_port, h);
        break;
    case 30340:
        handle_space_set_owners(reply_port, h);
        break;
    case 30342:
        handle_space_remove_owner(reply_port, h);
        break;
    case 30343:
        handle_space_copy_shape(reply_port, h, 0);
        break;
    case 30344:
        handle_space_set_shape(reply_port, h);
        break;
    case 30345:
        handle_space_get_transform(reply_port, h);
        break;
    case 30347:
        handle_space_get_absolute_level(reply_port, h);
        break;
    case 30349:
        handle_space_with_name(reply_port, h);
        break;
    case 30350:
        handle_space_reset_menubar(reply_port, h);
        break;
    case 30352:
        handle_space_process_assign(reply_port, h, 0);
        break;
    case 30353:
        handle_space_process_assign(reply_port, h, 1);
        break;
    case 30356:
        handle_space_copy_managed_display_spaces(reply_port, h);
        break;
    case 30357:
        handle_space_move_display_index(reply_port, h);
        break;
    case 30359:
        handle_space_managed_set_current(reply_port, h);
        break;
    case 30362:
        handle_space_copy_shape(reply_port, h, 1);
        break;
    case 30368:
        handle_space_revealed_menubar(reply_port, h);
        break;
    case 30372:
        handle_space_copy_display_for_space(reply_port, h);
        break;
    case 30373:
        handle_space_display_allows_window(reply_port, h);
        break;
    case 30374:
        handle_space_move_windows_managed(reply_port, h);
        break;
    case 30412:
        handle_space_get_rect(reply_port, h);
        break;
    case 30427:
        handle_space_permitted_resize(reply_port, h);
        break;
    case 30432:
        handle_space_add_windows_one(reply_port, h);
        break;
    case 30442:
        handle_space_get_alpha(reply_port, h);
        break;
    case 30443:
        handle_space_set_alpha(reply_port, h);
        break;
    case 30497:
        handle_space_menubar_visibility_override(reply_port, h);
        break;
    case 30553:
        handle_space_copy_session_space_state(reply_port, h);
        break;
    case CA_MSG_WIN_SET_SURFACE:
        handle_win_set_surface(reply_port, h);
        break;
    case CA_MSG_WIN_SET_ATTRS:
        handle_win_set_attrs(reply_port, h);
        break;
    case CA_MSG_WIN_SET_BACKDROP:
        handle_win_set_backdrop(reply_port, h);
        break;
    case CA_MSG_WIN_GET_BACKDROP:
        handle_win_get_backdrop(reply_port, h);
        break;
    case CA_MSG_WIN_SET_SHADOW_RIM:
        handle_win_set_shadow_rim(reply_port, h);
        break;
    case CA_MSG_WIN_GET_SHADOW_RIM:
        handle_win_get_shadow_rim(reply_port, h);
        break;
    case CA_MSG_WIN_FLUSH:
        handle_win_flush(reply_port, h);
        break;
    case CA_MSG_WIN_SET_TITLE:
        handle_win_set_title(reply_port, h);
        break;
    case CA_MSG_WIN_GET_STATE:
        handle_win_get_state(reply_port, h);
        break;
    case CA_MSG_DESKTOP_CONTROL:
        handle_desktop_control(reply_port, h, conn);
        break;
    case CA_MSG_WIN_WM_ACTION:
        handle_win_wm_action(reply_port, h, conn);
        break;
    case CA_MSG_WM_QUERY:
        handle_wm_query(reply_port, h);
        break;
    case CA_MSG_WIN_LIST:
        handle_win_list(reply_port, h);
        break;
    case CA_MSG_WIN_ACTIVATE:
        handle_win_activate(reply_port, h);
        break;
    case CA_MSG_SET_HARMONY_PREFS:
        handle_set_harmony_prefs(reply_port, h);
        break;
    case CA_MSG_GET_HARMONY_PREFS:
        handle_get_harmony_prefs(reply_port, h);
        break;
    case CA_MSG_DRAG_REGISTER_PORT:
        handle_drag_register_port(reply_port, h, conn);
        break;
    case CA_MSG_WIN_SET_ACCEPTS_DRAG:
        handle_win_set_accepts_drag(reply_port, h);
        break;
    case CA_MSG_DRAG_BEGIN:
        handle_drag_begin(reply_port, h, conn);
        break;
    case CA_MSG_DRAG_MOVE:
        handle_drag_move(reply_port, h);
        break;
    case CA_MSG_DRAG_DROP:
        handle_drag_drop(reply_port, h);
        break;
    case CA_MSG_DRAG_REPLY:
        handle_drag_reply(reply_port, h);
        break;
    case CA_MSG_DRAG_DROP_RESULT:
        handle_drag_drop_result(reply_port, h);
        break;
    case CA_MSG_DRAG_CANCEL:
        handle_drag_cancel(reply_port, h);
        break;
    case CA_MSG_DRAG_QUERY:
        handle_drag_query(reply_port, h);
        break;
    case CA_MSG_WIN_SET_SIZE_LIMITS:
        handle_win_set_size_limits(reply_port, h);
        break;
    case CA_MSG_WIN_SET_INPUT_RECT:
        handle_win_set_input_rect(reply_port, h);
        break;
    case CA_MSG_APP_POLICY_QUERY:
        handle_app_policy_query(reply_port, h);
        break;
    case CA_MSG_APP_HIDDEN:
        handle_app_hidden(reply_port, h, conn);
        break;
    default:
        if (ca_render_server_dispatch(h))
            break;
        fprintf(stderr,
                "W4SKY [EDEN-UNIMPL] SkyLightServer id=%d size=%u -- "
                "error reply MIG_BAD_ID\n",
                id, h->msgh_size);
        fflush(stderr);
        reply_error(reply_port, req_bits, id);
        break;
    }
}

static void *serve_thread(void *arg) {
    serve_arg_t *a = arg;
    mach_port_t port = a->port;
    struct sconn *conn = a->conn;
    free(a);
    unsigned char *buf = malloc(RECV_BUFSZ);
    if (buf == NULL) {
        sconn_release(conn);
        return NULL;
    }
    for (;;) {
        mach_msg_header_t *h = (mach_msg_header_t *)buf;
        memset(buf, 0, RECV_BUFSZ);
        mach_msg_option_t rcv_opts = MACH_RCV_MSG |
                                     MACH_RCV_TRAILER_TYPE(MACH_MSG_TRAILER_FORMAT_0) |
                                     MACH_RCV_TRAILER_ELEMENTS(MACH_RCV_TRAILER_AUDIT);
        kern_return_t kr =
            mach_msg(h, rcv_opts, 0, RECV_BUFSZ, port, MACH_PORT_NULL, MACH_PORT_NULL);
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "W4SKY recv port=%u kr=%d stop\n", port, (int)kr);
            fflush(stderr);
            break;
        }
        if (h->msgh_size < sizeof(*h) || h->msgh_size > RECV_BUFSZ) {
            fprintf(stderr, "W4SKY bad size=%u id=%d drop\n", h->msgh_size, h->msgh_id);
            continue;
        }
        dispatch(h, conn);
        cleanup_descriptors(h);
    }
    free(buf);
    sconn_release(conn);
    return NULL;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    g_sky_oslog = os_log_create("com.apple.SkyLight", "compositor");
    setvbuf(stderr, NULL, _IONBF, 0);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGHUP, SIG_IGN);
    signal(SIGCHLD, SIG_IGN);
    make_uuid();
    {
        uint32_t r = rand32();
        pthread_mutex_lock(&g_lock);
        g_counter = r & 0xffffu;
        g_seq = r;
        pthread_mutex_unlock(&g_lock);
    }
    int ok = 0;
    mach_port_t carender = MACH_PORT_NULL;
    for (unsigned int i = 0; i < N_NAMES; i++) {
        mach_port_t p = MACH_PORT_NULL;
        kern_return_t kr = bootstrap_check_in(bootstrap_port, kNames[i], &p);
        fprintf(stderr, "W4SKY checkin %s kr=%d port=%u\n", kNames[i], (int)kr, p);
        if (strcmp(kNames[i], "com.apple.CARenderServer") == 0)
            carender = p;
        if (kr == KERN_SUCCESS && p != MACH_PORT_NULL) {
            ok++;
            spawn_serve(p, NULL);
        }
    }
    if (ok == 0) {
        fprintf(stderr, "W4SKY FAIL no service checked in\n");
        SKY_LOG_ERROR("no Mach services checked in");
        return 1;
    }
    sls_load_harmony_prefs_startup();
    sl_cursor_registry_init(&g_cursor_reg);
    sl_transition_registry_init(&g_transitions);
    sl_conn_props_init(&g_conn_props);
    sl_space_init(&g_spaces);
    sl_tap_registry_init(&g_taps);
    sl_hotkey_registry_init(&g_hotkeys);
    ca_render_server_init();
    {
        uint32_t dw = 0, dh = 0;
        ca_render_server_get_display_size(&dw, &dh);
        if (dw > 0 && dh > 0) {
            pthread_mutex_lock(&g_wlock);
            g_cursor_x = (int32_t)(dw / 2);
            g_cursor_y = (int32_t)(dh / 2);
            g_cursor_initialized = 1;
            sls_input_publish_locked();
            pthread_mutex_unlock(&g_wlock);
            ca_render_server_composite_and_present(NULL, NULL, NULL, NULL);
        }
        /* Seed notifyd focus state to 0 silently (without broadcasting focusChanged) so
         * new clients read accurate state while surviving apps are not stripped of key
         * focus across a WindowServer restart. Commit wid 0 (not g_focused_wid), then
         * publish after unlocking if a client already gained focus during startup. */
        int pub_focus = 0;
        pthread_mutex_lock(&g_focus_pub_lock);
        (void)ca_focus_notify_seed_zero(&g_focus_notify_state, &g_focus_notify_token,
                                        NOTIFY_TOKEN_INVALID, &k_sls_focus_notify_ops, NULL);
        pthread_mutex_lock(&g_wlock);
        pub_focus = sls_focus_notify_needed_locked();
        pthread_mutex_unlock(&g_wlock);
        pthread_mutex_unlock(&g_focus_pub_lock);
        if (pub_focus)
            sls_focus_notify_publish();

        /* Seed lock-shield state to 0 (unlocked) once at startup; if a shield
         * already became active during startup, publish 1 after unlocking. */
        int pub_shield = 0;
        pthread_mutex_lock(&g_shield_pub_lock);
        (void)ca_focus_notify_seed_zero(&g_shield_notify_state, &g_shield_notify_token,
                                        NOTIFY_TOKEN_INVALID, &k_sls_shield_notify_ops, NULL);
        pthread_mutex_lock(&g_wlock);
        pub_shield = sls_shield_notify_needed_locked();
        pthread_mutex_unlock(&g_wlock);
        pthread_mutex_unlock(&g_shield_pub_lock);
        if (pub_shield)
            sls_shield_notify_publish();

        /* Seed event-driven shell notifyd topics to generation 0 silently. */
        pthread_mutex_lock(&g_winlist_pub_lock);
        (void)sls_topic_counter_seed_zero(&g_winlist_topic, NOTIFY_TOKEN_INVALID, &k_sls_topic_ops,
                                          CA_WINDOW_LIST_NOTIFY_NAME);
        pthread_mutex_unlock(&g_winlist_pub_lock);
        pthread_mutex_lock(&g_dispgeom_pub_lock);
        (void)sls_topic_counter_seed_zero(&g_dispgeom_topic, NOTIFY_TOKEN_INVALID, &k_sls_topic_ops,
                                          CA_DISPLAY_GEOMETRY_NOTIFY_NAME);
        pthread_mutex_unlock(&g_dispgeom_pub_lock);
        pthread_mutex_lock(&g_menubar_pub_lock);
        (void)sls_topic_counter_seed_zero(&g_menubar_topic, NOTIFY_TOKEN_INVALID, &k_sls_topic_ops,
                                          CA_MENUBAR_STATE_NOTIFY_NAME);
        pthread_mutex_unlock(&g_menubar_pub_lock);
    }
    fprintf(stderr, "W4SKY ready ports=%d CARenderServer=%u uuid=%s t_ms=%lld\n", ok, carender,
            g_uuid, (long long)(sky_mono_ns() / 1000000LL));
    fflush(stderr);
    (void)notify_post("org.edenos.skylight.serverRestarted");
    {
        char ready_msg[256];
        snprintf(ready_msg, sizeof(ready_msg),
                 "SkyLightServer ready ports=%d CARenderServer=%u uuid=%s", ok, carender, g_uuid);
        sky_emit_ready_oslog(ready_msg);
    }
    spawn_hid_thread();
    /* Event-paced kqueue compositor loop: sleeps at ~0% CPU when idle */
    ca_render_server_run_compositor_loop();
    return 0;
}
