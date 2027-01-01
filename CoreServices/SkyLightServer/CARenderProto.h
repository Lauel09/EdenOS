/* SPDX-License-Identifier: MPL-2.0
 * CARenderProto.h -- Eden-private Mach IPC wire protocol between
 * QuartzCore/SkyLight clients and SkyLightServer (com.apple.CARenderServer).
 * CANON Phase 4D + Desktop GUI Basics.
 *
 * Message IDs 50101..50116 (replies 50201..50216) sit outside Apple's
 * observed 30xxx (window) and 40xxx (session/connect) MIG ranges.
 */
#ifndef _CA_RENDER_PROTO_H_
#define _CA_RENDER_PROTO_H_

#include <stddef.h>
#include <stdint.h>
#include <mach/mach.h>

#define CA_RENDER_SERVICE_NAME "com.apple.CARenderServer"

/* Desktop GUI layout constants */
#define CA_MENUBAR_HEIGHT 30
#define CA_TITLEBAR_HEIGHT 26
#define CA_TITLE_MAX 64
#define CA_APP_NAME_MAX 56

/* Request message IDs (reply = req + 100) */
#define CA_MSG_CREATE_CONTEXT 50101
#define CA_MSG_DESTROY_CONTEXT 50102
#define CA_MSG_COMMIT_TREE 50103
#define CA_MSG_RENDER_TO_SURF 50104
#define CA_MSG_PRESENT_SURF 50105
#define CA_MSG_GET_DISPLAY_INFO 50106

/* SkyLight multi-window IOSurface backing store & compositor messages */
#define CA_MSG_WIN_SET_SURFACE 50110
#define CA_MSG_WIN_SET_ATTRS 50111
#define CA_MSG_WIN_FLUSH 50112
#define CA_MSG_PRESENT_SURF_PORT 50113
#define CA_MSG_WIN_SET_TITLE 50114
#define CA_MSG_WIN_GET_STATE 50115
#define CA_MSG_DESKTOP_CONTROL 50116
#define CA_MSG_DISPLAY_PROPERTIES 50117
#define CA_MSG_WIN_WM_ACTION 50118
#define CA_MSG_WM_QUERY 50119
#define CA_MSG_DISPLAY_MODESET 50120
#define CA_MSG_WIN_LIST 50121
#define CA_MSG_WIN_ACTIVATE 50122
#define CA_MSG_CURSOR_SET 50123
#define CA_MSG_COMP_STATS 50124
#define CA_MSG_WIN_SET_BACKDROP 50125
#define CA_MSG_WIN_GET_BACKDROP 50126
#define CA_MSG_WIN_SET_SHADOW_RIM 50127
#define CA_MSG_WIN_GET_SHADOW_RIM 50128
#define CA_MSG_SET_HARMONY_PREFS 50129
#define CA_MSG_GET_HARMONY_PREFS 50130

/* Phase 8 P8-DSK-1: Cross-Process Drag-and-Drop IPC */
#define CA_MSG_DRAG_REGISTER_PORT 50131
#define CA_MSG_WIN_SET_ACCEPTS_DRAG 50132
#define CA_MSG_DRAG_BEGIN 50133
#define CA_MSG_DRAG_MOVE 50134
#define CA_MSG_DRAG_DROP 50135
#define CA_MSG_DRAG_REPLY 50136
#define CA_MSG_DRAG_DROP_RESULT 50137
#define CA_MSG_DRAG_CANCEL 50138
#define CA_MSG_DRAG_QUERY 50139

/* Phase 8 P8-PERF-3: Capture client mirror attach/detach */
#define CA_MSG_CAPTURE_CLIENT 50140
#define CA_CAPTURE_ACT_DETACH 0u
#define CA_CAPTURE_ACT_ATTACH 1u
#define CA_CAPTURE_ACT_QUERY 2u

/* P1-LIVE-72: Per-window app min/max size limits (physical pixels; 0 = unconstrained) */
#define CA_MSG_WIN_SET_SIZE_LIMITS 50141

/* Per-window interactive input sub-rect (window-relative physical pixels;
 * enabled=0 restores full-window hit-testing). */
#define CA_MSG_WIN_SET_INPUT_RECT 50142
/* Runtime NSApplicationActivationPolicy lookup for Dock tile visibility. */
#define CA_MSG_APP_POLICY_QUERY 50143
/* Process-wide application hide/show state (Process Manager ShowHideProcess). */
#define CA_MSG_APP_HIDDEN 50144
#define CA_APP_HIDDEN_ACT_SET 1u
#define CA_APP_HIDDEN_ACT_GET 2u
/* Mach-port IOSurface render target (PR 3, #447). */
#define CA_MSG_RENDER_TO_SURF_PORT 50145
/* Issue #509: Screenshot capture returning OOL BGRA snapshot of comp_surface. */
#define CA_MSG_CAPTURE_SNAPSHOT 50146

#define CA_DRAG_PBOARD_MAX 128

/* EdenOS Harmony Design System preference enums (P8-HARM-3) */
#define SL_HARMONY_THEME_MODERN 0u
#define SL_HARMONY_THEME_CLASSIC 1u

#define SL_HARMONY_ACCENT_TEAL 0u
#define SL_HARMONY_ACCENT_SAGE 1u
#define SL_HARMONY_ACCENT_AMBER 2u
#define SL_HARMONY_ACCENT_TERRACOTTA 3u
#define SL_HARMONY_ACCENT_INDIGO 4u
#define SL_HARMONY_ACCENT_GRAPHITE 5u

#define SL_HARMONY_THEME_ID_MAX 64u
#define SL_HARMONY_PREF_THEME_FAMILY (1u << 0)
#define SL_HARMONY_PREF_ACCENT_COLOR (1u << 1)
#define SL_HARMONY_PREF_BACKDROP_BLUR (1u << 2)
#define SL_HARMONY_PREF_REDUCE_MOTION (1u << 3)
#define SL_HARMONY_PREF_INCREASE_CONTRAST (1u << 4)
#define SL_HARMONY_PREF_DARK_MODE (1u << 5)
#define SL_HARMONY_PREF_THEME_ID (1u << 6)
#define SL_HARMONY_PREF_ALL 0x1Fu

/* Backdrop vibrancy material presets (matching NSVisualEffectMaterial) */
#define SL_BACKDROP_MATERIAL_NONE 0
#define SL_BACKDROP_MATERIAL_TITLEBAR 1
#define SL_BACKDROP_MATERIAL_MENU 2
#define SL_BACKDROP_MATERIAL_POPOVER 3
#define SL_BACKDROP_MATERIAL_SIDEBAR 4
#define SL_BACKDROP_MATERIAL_HUD_WINDOW 5
#define SL_BACKDROP_MATERIAL_DOCK 6
#define SL_BACKDROP_MATERIAL_FULLSCREEN_UI 7
#define SL_BACKDROP_MATERIAL_MENUBAR 8
#define SL_BACKDROP_MATERIAL_MAX 8

/* Backdrop appearance modes */
#define SL_BACKDROP_APPEARANCE_AUTO 0
#define SL_BACKDROP_APPEARANCE_LIGHT 1
#define SL_BACKDROP_APPEARANCE_DARK 2

#define CA_WIN_ATTR_ALPHA (1u << 0)
#define CA_WIN_ATTR_LEVEL (1u << 1)
#define CA_WIN_ATTR_OPAQUE (1u << 2)
#define CA_WIN_ATTR_TITLED (1u << 3)
#define CA_WIN_ATTR_MENUBAR_EXTRA (1u << 4)
/* Window is click-through (AppKit ignoresMouseEvents and tooltip windows). */
#define CA_WIN_ATTR_IGNORES_MOUSE_EVENTS (1u << 5)

/* Window manager actions (CA_MSG_WIN_WM_ACTION) */
#define CA_WM_ACT_MINIMIZE 1u
#define CA_WM_ACT_DEMINIATURIZE 2u
#define CA_WM_ACT_ZOOM 3u
#define CA_WM_ACT_FOCUS 4u
#define CA_WM_ACT_SET_APP_MENU 5u
#define CA_WM_ACT_RESIZE 6u
#define CA_WM_ACT_SWITCHER_OPEN 7u
#define CA_WM_ACT_SWITCHER_COMMIT 8u
#define CA_WM_ACT_SWITCHER_CANCEL 9u
#define CA_WM_ACT_SET_DOCK_RECT 10u
#define CA_WM_ACT_SET_APPEARANCE 11u
#define CA_WM_ACT_SET_CURSOR_SHAPE 12u
#define CA_WM_ACT_SESSION_RESET 13u
#define CA_WM_ACT_GRAB_BEGIN 14u
#define CA_WM_ACT_GRAB_END 15u
#define CA_WM_ACT_SET_KEY 16u /* AppKit became key; focus without raising/reordering */
#define CA_WM_ACT_SET_ACTIVATION_POLICY 17u /* current NSApplicationActivationPolicy */

/* Modal input grab flags (CA_WM_ACT_GRAB_BEGIN in req->w) */
#define CA_INPUT_GRAB_DEFAULT 0u
#define CA_INPUT_GRAB_WINDOW_ONLY (1u << 0)

/* Lock-screen / shielding window level (matches kCGShieldingWindowLevel) */
#define CA_SHIELDING_WINDOW_LEVEL 2147483629

/* Darwin notifyd topic published by SkyLightServer on lock-shield state changes.
 * State payload: 1 = locked (active shield onscreen), 0 = unlocked.
 * Set once at startup and updated (notify_set_state then notify_post) on every
 * lock/unlock transition. org.edenos.loginwindow.lockScreen remains the lock request. */
#define CA_SHIELD_STATE_NOTIFY_NAME "org.edenos.skylight.shieldStateChanged"

/* Darwin notifyd topic published by SkyLightServer when a modal input grab is
 * automatically dismissed (outside click, screen lock, owner exit, window close,
 * replacement, or session reset). State payload packs (reason << 32) | wid. */
#define CA_INPUT_GRAB_DISMISSED_NOTIFY_NAME "org.edenos.skylight.inputGrabDismissed"
#define CA_GRAB_DISMISS_NONE 0u
#define CA_GRAB_DISMISS_OUTSIDE_CLICK 1u
#define CA_GRAB_DISMISS_SHIELD 2u
#define CA_GRAB_DISMISS_OWNER_EXIT 3u
#define CA_GRAB_DISMISS_WINDOW_CLOSED 4u
#define CA_GRAB_DISMISS_REPLACED 5u
#define CA_GRAB_DISMISS_SESSION_RESET 6u

/* Event-driven shell notifyd topics (monotonic uint64_t generation counter
 * payload, seeded to 0 at SkyLightServer startup without posting). */
#define CA_WINDOW_LIST_NOTIFY_NAME "org.edenos.skylight.windowListChanged"
#define CA_DISPLAY_GEOMETRY_NOTIFY_NAME "org.edenos.skylight.displayGeometryChanged"
#define CA_MENUBAR_STATE_NOTIFY_NAME "org.edenos.skylight.menuBarStateChanged"
#define CA_OVERLAY_OPENED_NOTIFY_NAME "org.edenos.harmony.overlayOpened"
#define CA_GRAB_DISMISS_PACK(reason, wid)                                                          \
    ((((uint64_t)(uint32_t)(reason)) << 32) | (uint64_t)(uint32_t)(wid))
#define CA_GRAB_DISMISS_REASON(state) ((uint32_t)(((uint64_t)(state)) >> 32))
#define CA_GRAB_DISMISS_WID(state) ((uint32_t)((uint64_t)(state) & 0xFFFFFFFFu))

/* One-way server->client Mach notification sent to client event port */
#define CA_NOTIFY_SCALE_CHANGED 50301

/* One-way async server->client drag notifications (0ms timeout, never blocks compositor) */
#define SLS_EVT_DRAG_ENTER 50310
#define SLS_EVT_DRAG_MOVE 50311
#define SLS_EVT_DRAG_LEAVE 50312
#define SLS_EVT_DRAG_DROP 50313
#define SLS_EVT_DRAG_FEEDBACK 50314
#define SLS_EVT_DRAG_END 50315

/* Built-in macOS cursor shapes (CA_WM_ACT_SET_CURSOR_SHAPE) */
#define CA_CURSOR_ARROW 0u
#define CA_CURSOR_IBEAM 1u
#define CA_CURSOR_POINTING_HAND 2u
#define CA_CURSOR_RESIZE_EW 3u
#define CA_CURSOR_RESIZE_NS 4u
#define CA_CURSOR_RESIZE_NWSE 5u
#define CA_CURSOR_RESIZE_NESW 6u

#define CA_MENU_ITEMS_MAX 128
#define CA_SWITCHER_MAX_APPS 16

/* Desktop control actions */
#define CA_DESKTOP_ACT_SESSION_READY 1u
#define CA_DESKTOP_ACT_TICK 2u
#define CA_DESKTOP_ACT_QUERY 3u
#define CA_DESKTOP_ACT_LOGIN_SCREEN 4u
#define CA_DESKTOP_ACT_INPUT_STATE 5u
#define CA_DESKTOP_ACT_POINTER_WARP 6u
#define CA_DESKTOP_ACT_POINTER_ASSOCIATE 7u

/* Display properties actions (CA_MSG_DISPLAY_PROPERTIES) */
#define CA_DISP_PROP_GET 0u
#define CA_DISP_PROP_SET_SCALE 1u
#define CA_DISP_PROP_REPROBE 2u

/* Default logical resolution when no live GOP/ramfb framebuffer is attached */
#define CA_DEFAULT_DISP_WIDTH 1280u
#define CA_DEFAULT_DISP_HEIGHT 800u

/* Layer node flags */
#define CA_NODE_HIDDEN (1u << 0)
#define CA_NODE_MASKS_TO_BOUNDS (1u << 1)
#define CA_NODE_HAS_BGCOLOR (1u << 2)
#define CA_NODE_HAS_IOSURFACE (1u << 3)

#define CA_MAX_TREE_NODES 512

typedef struct ca_layer_node {
    uint32_t node_id;
    int32_t parent_index; /* -1 for root layer */
    float x, y, w, h;     /* frame in parent coordinates */
    float opacity;        /* 0.0 .. 1.0 */
    float z_position;
    float corner_radius;
    uint32_t flags;
    float bg_r, bg_g, bg_b, bg_a;
    uint32_t iosurface_id; /* informational IOSurfaceID, 0 if none */
    uint32_t content_w;
    uint32_t content_h;
    uint32_t surface_port_index; /* index into surface_ports_ool, or UINT32_MAX */
} ca_layer_node_t;

typedef struct ca_msg_create_req {
    mach_msg_header_t header;
    uint32_t client_pid;
    uint32_t display_id;
    float level;
    uint32_t flags;
} ca_msg_create_req_t;

typedef struct ca_msg_create_rep {
    mach_msg_header_t header;
    int32_t status;
    uint32_t context_id;
} ca_msg_create_rep_t;

typedef struct ca_msg_destroy_req {
    mach_msg_header_t header;
    uint32_t context_id;
} ca_msg_destroy_req_t;

typedef struct ca_msg_destroy_rep {
    mach_msg_header_t header;
    int32_t status;
} ca_msg_destroy_rep_t;

typedef struct ca_msg_commit_req {
    mach_msg_header_t header;
    mach_msg_body_t body;
    mach_msg_ool_descriptor_t nodes_ool;
    mach_msg_ool_ports_descriptor_t surface_ports_ool;
    uint32_t context_id;
    uint32_t node_count;
    uint32_t present_now; /* 1 = composite & present to /dev/fb */
    uint32_t surface_port_count;
} ca_msg_commit_req_t;

typedef struct ca_msg_commit_rep {
    mach_msg_header_t header;
    int32_t status;
    uint32_t commit_seq;
    uint32_t compositor_surface_id;
    uint32_t presented;
    uint32_t disp_width;
    uint32_t disp_height;
    uint32_t disp_bpp;
    uint32_t disp_stride;
} ca_msg_commit_rep_t;

typedef struct ca_msg_render_req {
    mach_msg_header_t header;
    uint32_t context_id;        /* 0 = all committed contexts */
    uint32_t target_surface_id; /* legacy; rejected in PR 3 (#447) */
    int32_t offset_x;
    int32_t offset_y;
} ca_msg_render_req_t;

typedef struct ca_msg_render_port_req {
    mach_msg_header_t header;
    mach_msg_body_t body;
    mach_msg_port_descriptor_t surface_port;
    uint32_t context_id; /* 0 = all committed contexts */
    int32_t offset_x;
    int32_t offset_y;
} ca_msg_render_port_req_t;

typedef struct ca_msg_render_rep {
    mach_msg_header_t header;
    int32_t status;
    uint32_t rendered_nodes;
    uint32_t surface_seed;
} ca_msg_render_rep_t;

typedef struct ca_msg_present_req {
    mach_msg_header_t header;
    uint32_t display_id;
    uint32_t surface_id; /* W8 global IOSurfaceID */
} ca_msg_present_req_t;

typedef struct ca_msg_present_rep {
    mach_msg_header_t header;
    int32_t status;
    uint32_t present_seq;
    uint32_t disp_width;
    uint32_t disp_height;
    uint32_t disp_bpp;
    uint32_t disp_stride;
    uint32_t frame_crc;
} ca_msg_present_rep_t;

typedef struct ca_msg_dispinfo_req {
    mach_msg_header_t header;
    uint32_t display_id;
} ca_msg_dispinfo_req_t;

typedef struct ca_msg_dispinfo_rep {
    mach_msg_header_t header;
    int32_t status;
    uint32_t fb_available;
    uint32_t disp_width;
    uint32_t disp_height;
    uint32_t disp_bpp;
    uint32_t disp_stride;
    uint32_t compositor_surface_id;
    uint32_t present_seq;
    uint32_t last_frame_crc;
} ca_msg_dispinfo_rep_t;

#define CA_WIN_SET_SURFACE_FLAG_DIRTY_RECT (1u << 0)
#define CA_WIN_SET_SURFACE_FLAG_DROP_PREV (1u << 1)

typedef struct ca_msg_win_set_surface_req {
    mach_msg_header_t header;
    mach_msg_body_t body;
    mach_msg_port_descriptor_t surface_port;
    uint32_t wid;
    uint32_t flags;
    int32_t dirty_x;
    int32_t dirty_y;
    int32_t dirty_w;
    int32_t dirty_h;
} ca_msg_win_set_surface_req_t;

typedef struct ca_msg_win_set_attrs_req {
    mach_msg_header_t header;
    uint32_t wid;
    uint32_t mask;
    float alpha;
    int32_t level;
    uint32_t opaque;
    uint32_t ignores_mouse_events;
} ca_msg_win_set_attrs_req_t;

typedef struct ca_msg_win_flush_req {
    mach_msg_header_t header;
    uint32_t wid;
    int32_t dirty_x;
    int32_t dirty_y;
    int32_t dirty_w;
    int32_t dirty_h;
    uint32_t flags;
} ca_msg_win_flush_req_t;

typedef struct ca_msg_win_rep {
    mach_msg_header_t header;
    int32_t status;
    uint32_t surface_id;
    uint32_t width;
    uint32_t height;
    uint32_t present_seq;
    uint32_t frame_crc;
} ca_msg_win_rep_t;

typedef struct ca_msg_present_port_req {
    mach_msg_header_t header;
    mach_msg_body_t body;
    mach_msg_port_descriptor_t surface_port;
    uint32_t display_id;
} ca_msg_present_port_req_t;

typedef struct ca_msg_win_set_title_req {
    mach_msg_header_t header;
    uint32_t wid;
    uint32_t titled; /* 1 = draw titlebar + buttons + border */
    char title[CA_TITLE_MAX];
} ca_msg_win_set_title_req_t;

typedef struct ca_msg_win_get_state_req {
    mach_msg_header_t header;
    uint32_t wid;
} ca_msg_win_get_state_req_t;

typedef struct ca_msg_win_state_rep {
    mach_msg_header_t header;
    int32_t status;
    uint32_t wid;
    int32_t x;
    int32_t y;
    int32_t w;
    int32_t h;
    uint32_t onscreen;
    uint32_t titled;
    uint32_t focused;
    uint32_t closed_by_wm;
    uint64_t z_order;
    int32_t cursor_x;
    int32_t cursor_y;
    uint32_t cursor_btn;
    uint32_t focused_wid;
    uint32_t event_seq;
    char active_title[CA_TITLE_MAX];
    uint32_t hover_button;   /* 0=none, 1=close, 2=minimize, 3=zoom */
    uint32_t pressed_button; /* 0=none, 1=close, 2=minimize, 3=zoom */
    uint32_t live_resizing;  /* 1 while WM drag-resize is active */
} ca_msg_win_state_rep_t;

typedef struct ca_msg_desktop_ctrl_req {
    mach_msg_header_t header;
    uint32_t action;
    uint32_t flags;
    char label[CA_TITLE_MAX];
    float arg_x; /* POINTER_WARP: logical points, top-left */
    float arg_y;
    int32_t arg_i; /* POINTER_ASSOCIATE: 0/1 */
} ca_msg_desktop_ctrl_req_t;

_Static_assert(offsetof(ca_msg_desktop_ctrl_req_t, arg_x) == 96u,
               "ca_msg_desktop_ctrl_req_t.arg_x offset changed");
_Static_assert(sizeof(ca_msg_desktop_ctrl_req_t) == 108u,
               "ca_msg_desktop_ctrl_req_t layout changed");

typedef struct ca_msg_desktop_ctrl_rep {
    mach_msg_header_t header;
    int32_t status;
    uint32_t session_ready;
    uint32_t disp_width;
    uint32_t disp_height;
    int32_t cursor_x;
    int32_t cursor_y;
    uint32_t focused_wid;
    uint32_t present_seq;
    uint32_t frame_crc;
    /* Global hardware input state (pressed buttons and keys).  Buttons use
     * the HID/CGMouseButton bit order (bit 0 left, 1 right, 2 center).  Keys
     * are a 128-bit bitset indexed by macOS virtual keycode (kVK). */
    uint32_t input_buttons;
    uint64_t input_flags;
    uint64_t input_keys[2];
    /* Pointer state from the same server snapshot.  cursor_x/y stay backing
     * pixels for existing desktop clients; cursor_x_pt/y_pt are logical
     * points.  mouse_delta is the last pointer-motion delta in backing pixels. */
    float cursor_x_pt;
    float cursor_y_pt;
    float backing_scale;
    int32_t mouse_delta_x;
    int32_t mouse_delta_y;
    uint32_t pointer_associated;
} ca_msg_desktop_ctrl_rep_t;

_Static_assert(offsetof(ca_msg_desktop_ctrl_rep_t, input_buttons) == 60u,
               "ca_msg_desktop_ctrl_rep_t.input_buttons offset changed");
_Static_assert(offsetof(ca_msg_desktop_ctrl_rep_t, input_flags) == 64u,
               "ca_msg_desktop_ctrl_rep_t.input_flags offset changed");
_Static_assert(offsetof(ca_msg_desktop_ctrl_rep_t, input_keys) == 72u,
               "ca_msg_desktop_ctrl_rep_t.input_keys offset changed");
_Static_assert(offsetof(ca_msg_desktop_ctrl_rep_t, cursor_x_pt) == 88u,
               "ca_msg_desktop_ctrl_rep_t.cursor_x_pt offset changed");
_Static_assert(sizeof(ca_msg_desktop_ctrl_rep_t) == 112u,
               "ca_msg_desktop_ctrl_rep_t layout changed");

/* Cursor bitmap (CA_MSG_CURSOR_SET, one-way): premultiplied RGBA rows,
 * top-left origin, drawn with (hot_x,hot_y) at the pointer.  visible is a
 * per-client hide delta: 0 hides once (counts toward the client's hides),
 * 1 shows once (releases one of that client's hides), and 0xffffffff leaves
 * cursor visibility unchanged.  The server restores the pointer when a
 * client with outstanding hides disconnects. */
#define CA_CURSOR_MAX 32

typedef struct ca_msg_cursor_set_req {
    mach_msg_header_t header;
    uint32_t visible;
    int32_t hot_x;
    int32_t hot_y;
    uint32_t width;
    uint32_t height;
    uint8_t pixels[CA_CURSOR_MAX * CA_CURSOR_MAX * 4];
} ca_msg_cursor_set_req_t;

typedef struct ca_msg_disp_props_req {
    mach_msg_header_t header;
    uint32_t display_id;
    uint32_t action;       /* CA_DISP_PROP_* */
    float requested_scale; /* 1.0f or 2.0f for SET_SCALE */
    uint32_t flags;
} ca_msg_disp_props_req_t;

typedef struct ca_msg_disp_props_rep {
    mach_msg_header_t header;
    int32_t status;
    uint32_t fb_available;
    uint32_t pixel_width;
    uint32_t pixel_height;
    uint32_t logical_width;
    uint32_t logical_height;
    uint32_t disp_bpp;
    uint32_t disp_stride;
    float backing_scale;
    float default_scale;
    uint32_t present_seq;
    uint32_t last_frame_crc;
    uint32_t active_windows;
    uint32_t active_surfaces;
    uint32_t active_connections;
    uint32_t active_contexts;
} ca_msg_disp_props_rep_t;

typedef struct ca_msg_wm_action_req {
    mach_msg_header_t header;
    uint32_t wid;
    uint32_t action; /* CA_WM_ACT_* */
    int32_t x;
    int32_t y;
    int32_t w;
    int32_t h;
    char text[CA_MENU_ITEMS_MAX];
} ca_msg_wm_action_req_t;

typedef struct ca_msg_wm_query_req {
    mach_msg_header_t header;
    uint32_t wid; /* 0 = query focused/desktop only */
} ca_msg_wm_query_req_t;

typedef struct ca_msg_wm_query_rep {
    mach_msg_header_t header;
    int32_t status;
    uint32_t wid;
    int32_t x;
    int32_t y;
    int32_t w;
    int32_t h;
    uint32_t onscreen;
    uint32_t titled;
    uint32_t focused;
    uint32_t minimized;
    uint32_t zoomed;
    uint32_t closed_by_wm;
    uint32_t live_resizing;
    uint32_t resize_seq;
    uint64_t z_order;
    uint32_t focused_wid;
    int32_t active_pid;
    uint32_t switcher_active;
    uint32_t switcher_count;
    uint32_t switcher_selected;
    uint32_t present_seq;
    uint32_t disp_width;
    uint32_t disp_height;
    float backing_scale;
    uint32_t active_windows;
    uint32_t active_surfaces;
    char active_app[CA_TITLE_MAX];
    char active_title[CA_TITLE_MAX];
    char active_menu[CA_MENU_ITEMS_MAX];
    char switcher_selected_app[CA_TITLE_MAX];
} ca_msg_wm_query_rep_t;

typedef struct ca_msg_disp_modeset_req {
    mach_msg_header_t header;
    uint32_t display_id;
    uint32_t width;
    uint32_t height;
    uint32_t flags;
} ca_msg_disp_modeset_req_t;

#define CA_WIN_LIST_MAX 24

typedef struct ca_win_info {
    uint32_t wid;
    int32_t x;
    int32_t y;
    int32_t w;
    int32_t h;
    int32_t level;
    uint32_t onscreen;
    uint32_t minimized;
    uint32_t focused;
    uint32_t titled;
    char title[CA_TITLE_MAX];
    int32_t owner_pid;
    /* Sized so ca_msg_win_list_rep_t + Mach trailer stays <= 4096 bytes. */
    char app_name[CA_APP_NAME_MAX];
} ca_win_info_t;

/* The caller is routing a pointer event: include the window that a click has just hidden, so
 * that a late reader does not give that click to the window underneath. */
#define CA_WIN_LIST_FOR_INPUT 1u
/* Caller supplied physical pixel coordinates (query_x, query_y) in ca_msg_win_list_req_t.
 * Windows with an active input sub-rect exclude themselves when the point falls outside it,
 * while preserving their full window frame for coordinate conversion when included. */
#define CA_WIN_LIST_HAS_QUERY_POINT (1u << 1)
/* Synthetic full-screen modal-grab blocker sentinel wid in CA_WIN_LIST_FOR_INPUT replies.
 * Never matches any real client window ID, so outside clicks are swallowed cleanly. */
#define CA_INPUT_GRAB_BLOCKER_WID UINT32_MAX

typedef struct ca_msg_win_list_req {
    mach_msg_header_t header;
    uint32_t flags;
    int32_t query_x;
    int32_t query_y;
} ca_msg_win_list_req_t;

typedef struct ca_msg_win_list_rep {
    mach_msg_header_t header;
    int32_t status;
    uint32_t count;
    uint32_t focused_wid;
    ca_win_info_t wins[CA_WIN_LIST_MAX];
} ca_msg_win_list_rep_t;

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(ca_msg_win_list_rep_t) + sizeof(mach_msg_max_trailer_t) <= 4096u,
               "ca_msg_win_list_rep_t + max trailer must fit in 4096 bytes");
#endif

typedef struct ca_msg_win_activate_req {
    mach_msg_header_t header;
    uint32_t wid;        /* 0 = match by title prefix */
    uint32_t unminimize; /* 1 = restore if minimized */
    char title[CA_TITLE_MAX];
} ca_msg_win_activate_req_t;

typedef struct ca_msg_win_activate_rep {
    mach_msg_header_t header;
    int32_t status;
    uint32_t wid;
    uint32_t focused_wid;
} ca_msg_win_activate_rep_t;

typedef struct ca_msg_comp_stats_req {
    mach_msg_header_t header;
    uint32_t flags;
} ca_msg_comp_stats_req_t;

typedef struct ca_msg_comp_stats_rep {
    mach_msg_header_t header;
    int32_t status;
    uint64_t frames_total;
    uint64_t p99_us;
    uint64_t last_frame_us;
    uint32_t last_dirty_rects;
    uint32_t max_dirty_rects;
    uint64_t total_dirty_rects;
    uint64_t full_flushes;
    uint64_t last_teardown_us;
    uint32_t dead_cleanups;
    uint32_t dark_mode;
    float backing_scale;
    uint32_t scale_changes;
    uint64_t anim_frames;
    uint32_t anim_active;
    uint32_t shield_active;
    uint32_t shield_blocked_events;
    uint32_t session_resets;
    uint32_t active_windows;
    uint32_t active_surfaces;
    /* Phase 8 P8-PERF-3 telemetry (appended for backwards compatibility) */
    uint64_t dirty_pixels_copied;
    uint64_t readback_rects_count;
    uint64_t full_repaints;
    uint64_t vk_wait_idle_count;
    uint64_t frames_presented;
    uint64_t blur_buffer_bytes;
    uint32_t capture_clients;
    uint32_t direct_fb_active;
} ca_msg_comp_stats_rep_t;

typedef struct ca_msg_scale_notify {
    mach_msg_header_t header;
    float backing_scale;
    uint32_t scale_changes;
} ca_msg_scale_notify_t;

typedef struct ca_msg_win_set_backdrop_req {
    mach_msg_header_t header;
    uint32_t wid;
    int32_t material;
    int32_t appearance;
    float blur_radius;
    float corner_radius;
    float tint_opacity;
} ca_msg_win_set_backdrop_req_t;

typedef struct ca_msg_win_get_backdrop_req {
    mach_msg_header_t header;
    uint32_t wid;
} ca_msg_win_get_backdrop_req_t;

typedef struct ca_msg_win_get_backdrop_rep {
    mach_msg_header_t header;
    int32_t status;
    int32_t material;
    int32_t appearance;
    float blur_radius;
    float corner_radius;
    float tint_opacity;
} ca_msg_win_get_backdrop_rep_t;

typedef struct ca_msg_win_set_shadow_rim_req {
    mach_msg_header_t header;
    uint32_t wid;
    float std_dev;
    float density;
    int32_t offset_x;
    int32_t offset_y;
    int32_t flags;
} ca_msg_win_set_shadow_rim_req_t;

typedef struct ca_msg_win_get_shadow_rim_req {
    mach_msg_header_t header;
    uint32_t wid;
} ca_msg_win_get_shadow_rim_req_t;

typedef struct ca_msg_win_get_shadow_rim_rep {
    mach_msg_header_t header;
    int32_t status;
    float std_dev;
    float density;
    int32_t offset_x;
    int32_t offset_y;
    int32_t flags;
} ca_msg_win_get_shadow_rim_rep_t;

typedef struct ca_msg_harmony_prefs_req {
    mach_msg_header_t header;
    uint32_t mask;              /* 0 = apply all Harmony pref fields */
    uint32_t theme_family;      /* legacy SL_HARMONY_THEME_* */
    uint32_t accent_color;      /* SL_HARMONY_ACCENT_* */
    uint32_t backdrop_blur;     /* 0 = OFF (default), 1 = ON */
    uint32_t reduce_motion;     /* 0 = OFF, 1 = ON */
    uint32_t increase_contrast; /* 0 = OFF, 1 = ON */
    uint32_t dark_mode;         /* applied only when mask & SL_HARMONY_PREF_DARK_MODE */
    char theme_id[SL_HARMONY_THEME_ID_MAX]; /* canonical theme id when mask & SL_HARMONY_PREF_THEME_ID */
} ca_msg_harmony_prefs_req_t;

typedef struct ca_msg_harmony_prefs_rep {
    mach_msg_header_t header;
    int32_t status;
    uint32_t theme_family;
    uint32_t accent_color;
    uint32_t backdrop_blur;
    uint32_t reduce_motion;
    uint32_t increase_contrast;
    uint32_t dark_mode;
    uint64_t blur_cache_bytes;
    uint32_t blur_cache_cap_bytes;
    uint32_t prefs_seq;
    char theme_id[SL_HARMONY_THEME_ID_MAX];
} ca_msg_harmony_prefs_rep_t;

/* Phase 8 P8-DSK-1: Cross-Process Drag-and-Drop IPC messages */
typedef struct ca_msg_drag_register_port_req {
    mach_msg_header_t header;
    mach_msg_body_t body;
    mach_msg_port_descriptor_t drag_port;
} ca_msg_drag_register_port_req_t;

typedef struct ca_msg_win_set_accepts_drag_req {
    mach_msg_header_t header;
    uint32_t wid;
    uint32_t accepts;
} ca_msg_win_set_accepts_drag_req_t;

typedef struct ca_msg_drag_begin_req {
    mach_msg_header_t header;
    mach_msg_body_t body;
    mach_msg_port_descriptor_t
        surface_port; /* optional IOSurface Mach port (may be MACH_PORT_NULL) */
    uint32_t source_wid;
    uint32_t allowed_ops;
    int32_t x;
    int32_t y;
    int32_t img_w;
    int32_t img_h;
    int32_t hot_x;
    int32_t hot_y;
    char pboard_name[CA_DRAG_PBOARD_MAX];
} ca_msg_drag_begin_req_t;

typedef struct ca_msg_drag_begin_rep {
    mach_msg_header_t header;
    int32_t status;
    uint32_t session_id;
} ca_msg_drag_begin_rep_t;

typedef struct ca_msg_drag_move_req {
    mach_msg_header_t header;
    uint32_t session_id;
    int32_t x;
    int32_t y;
} ca_msg_drag_move_req_t;

typedef struct ca_msg_drag_reply_req {
    mach_msg_header_t header;
    uint32_t session_id;
    uint32_t target_wid;
    uint32_t accepted_op;
} ca_msg_drag_reply_req_t;

typedef struct ca_msg_drag_drop_result_req {
    mach_msg_header_t header;
    uint32_t session_id;
    uint32_t target_wid;
    uint32_t accepted;
    uint32_t performed_op;
} ca_msg_drag_drop_result_req_t;

typedef struct ca_msg_drag_cancel_req {
    mach_msg_header_t header;
    uint32_t session_id;
} ca_msg_drag_cancel_req_t;

typedef struct ca_msg_drag_query_req {
    mach_msg_header_t header;
    uint32_t flags;
} ca_msg_drag_query_req_t;

typedef struct ca_msg_drag_query_rep {
    mach_msg_header_t header;
    int32_t status;
    uint32_t active;
    uint32_t session_id;
    uint32_t source_wid;
    uint32_t target_wid;
    int32_t x;
    int32_t y;
    uint32_t allowed_ops;
    uint32_t accepted_op;
    int32_t overlay_w;
    int32_t overlay_h;
    uint32_t events_sent;
    char pboard_name[CA_DRAG_PBOARD_MAX];
} ca_msg_drag_query_rep_t;

typedef struct ca_msg_drag_event {
    mach_msg_header_t header;
    uint32_t session_id;
    uint32_t wid;
    int32_t x;
    int32_t y;
    uint32_t allowed_ops;
    uint32_t operation;
    uint32_t accepted;
    char pboard_name[CA_DRAG_PBOARD_MAX];
} ca_msg_drag_event_t;

typedef struct ca_msg_capture_client_req {
    mach_msg_header_t header;
    uint32_t action; /* CA_CAPTURE_ACT_* */
    uint32_t flags;
} ca_msg_capture_client_req_t;

typedef struct ca_msg_capture_client_rep {
    mach_msg_header_t header;
    int32_t status;
    uint32_t capture_clients;
    uint32_t compositor_surface_id;
    uint32_t disp_width;
    uint32_t disp_height;
} ca_msg_capture_client_rep_t;

typedef struct ca_msg_capture_snapshot_req {
    mach_msg_header_t header;
    uint32_t reserved;
} ca_msg_capture_snapshot_req_t;

typedef struct ca_msg_capture_snapshot_rep {
    mach_msg_header_t header;
    mach_msg_body_t body;
    mach_msg_ool_descriptor_t pixels;
    int32_t status;
    uint32_t disp_width;
    uint32_t disp_height;
    uint32_t disp_bpr;
} ca_msg_capture_snapshot_rep_t;

typedef struct ca_msg_win_set_size_limits_req {
    mach_msg_header_t header;
    uint32_t wid;
    int32_t min_w;
    int32_t min_h;
    int32_t max_w;
    int32_t max_h;
} ca_msg_win_set_size_limits_req_t;

typedef struct ca_msg_win_set_input_rect_req {
    mach_msg_header_t header;
    uint32_t wid;
    uint32_t enabled; /* 1 = restrict hit-testing to (x, y, w, h); 0 = full window */
    int32_t x;
    int32_t y;
    int32_t w;
    int32_t h;
} ca_msg_win_set_input_rect_req_t;

typedef struct ca_msg_app_policy_req {
    mach_msg_header_t header;
    int32_t pid;
} ca_msg_app_policy_req_t;

typedef struct ca_msg_app_policy_rep {
    mach_msg_header_t header;
    int32_t status;
    int32_t policy; /* 0 regular, 1 accessory, 2 prohibited; -1 if never set */
} ca_msg_app_policy_rep_t;

typedef struct ca_msg_app_hidden_req {
    mach_msg_header_t header;
    uint32_t action; /* CA_APP_HIDDEN_ACT_* */
    int32_t pid;
    uint32_t hidden; /* SET: 0 visible, 1 hidden */
} ca_msg_app_hidden_req_t;

typedef struct ca_msg_app_hidden_rep {
    mach_msg_header_t header;
    int32_t status; /* 0 found; 1000 no live connection for pid */
    uint32_t found;
    uint32_t hidden;
} ca_msg_app_hidden_rep_t;

#endif /* _CA_RENDER_PROTO_H_ */
