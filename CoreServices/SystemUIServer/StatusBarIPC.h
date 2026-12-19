/* SPDX-License-Identifier: MPL-2.0
 * StatusBarIPC.h -- Clean-room Mach IPC wire protocol between AppKit
 * NSStatusBar/NSStatusItem clients and /System/Library/CoreServices/SystemUIServer
 * (com.apple.systemuiserver).
 */
#ifndef _EDEN_STATUSBAR_IPC_H_
#define _EDEN_STATUSBAR_IPC_H_

#include <stdint.h>
#include <mach/mach.h>

#define EDEN_SUI_SERVICE_NAME  "com.apple.systemuiserver"

/* Core NSStatusBar / NSStatusItem opcodes (ABI-frozen for AppKit callers) */
#define SUI_MSG_ADD_ITEM        62001
#define SUI_MSG_UPDATE_ITEM     62002
#define SUI_MSG_REMOVE_ITEM     62003
#define SUI_MSG_QUERY           62004
#define SUI_MSG_ITEM_CLICKED    62010  /* Server -> Client callback port */

/* Extended P7-T9 opcodes (IOSurface icons, popover/action dispatch, rich query) */
#define SUI_MSG_ADD_ITEM_EX     62005
#define SUI_MSG_UPDATE_ITEM_EX  62006
#define SUI_MSG_DISPATCH_ACTION 62007
#define SUI_MSG_QUERY_EX        62008

#define SUI_TITLE_MAX           48
#define SUI_MAX_CLIENT_ITEMS    16

/* Active popover identifiers */
#define SUI_POPOVER_NONE        0u
#define SUI_POPOVER_SOUND       1u
#define SUI_POPOVER_NETWORK     2u
#define SUI_POPOVER_APPEARANCE  3u
#define SUI_POPOVER_CLOCK       4u

/* SUI_MSG_DISPATCH_ACTION action codes */
#define SUI_ACT_CLICK_ITEM        1u  /* arg1 = item_id */
#define SUI_ACT_OPEN_POPOVER      2u  /* arg1 = SUI_POPOVER_* */
#define SUI_ACT_CLOSE_POPOVER     3u
#define SUI_ACT_TOGGLE_APPEARANCE 4u
#define SUI_ACT_SET_VOLUME        5u  /* fval = 0.0..1.0 */
#define SUI_ACT_SET_MUTE          6u  /* arg1 = 0|1 */
#define SUI_ACT_REFRESH_NOW       7u

typedef struct sui_msg_add_req {
    mach_msg_header_t          header;
    mach_msg_body_t            body;
    mach_msg_port_descriptor_t callback_port; /* send right to client's recv port */
    int32_t                    pid;
    float                      length;
    uint32_t                   visible;
    char                       title[SUI_TITLE_MAX];
} sui_msg_add_req_t;

typedef struct sui_msg_add_ex_req {
    mach_msg_header_t          header;
    mach_msg_body_t            body;
    mach_msg_port_descriptor_t callback_port; /* send right to client's recv port */
    int32_t                    pid;
    float                      length;
    uint32_t                   visible;
    char                       title[SUI_TITLE_MAX];
    uint32_t                   icon_surface_id; /* optional IOSurfaceID (0 = none) */
    uint32_t                   flags;
} sui_msg_add_ex_req_t;

typedef struct sui_msg_add_rep {
    mach_msg_header_t header;
    int32_t           status;
    uint32_t          item_id;
    int32_t           screen_x;
    int32_t           screen_w;
} sui_msg_add_rep_t;

typedef struct sui_msg_update_req {
    mach_msg_header_t header;
    uint32_t          item_id;
    float             length;
    uint32_t          visible;
    char              title[SUI_TITLE_MAX];
} sui_msg_update_req_t;

typedef struct sui_msg_update_ex_req {
    mach_msg_header_t header;
    uint32_t          item_id;
    float             length;
    uint32_t          visible;
    char              title[SUI_TITLE_MAX];
    uint32_t          icon_surface_id;
    uint32_t          flags;
} sui_msg_update_ex_req_t;

typedef struct sui_msg_update_rep {
    mach_msg_header_t header;
    int32_t           status;
    int32_t           screen_x;
    int32_t           screen_w;
} sui_msg_update_rep_t;

typedef struct sui_msg_remove_req {
    mach_msg_header_t header;
    uint32_t          item_id;
} sui_msg_remove_req_t;

typedef struct sui_msg_remove_rep {
    mach_msg_header_t header;
    int32_t           status;
} sui_msg_remove_rep_t;

typedef struct sui_msg_clicked {
    mach_msg_header_t header;
    uint32_t          item_id;
    int32_t           screen_x;
    int32_t           screen_y;
    uint32_t          click_count;
} sui_msg_clicked_t;

typedef struct sui_msg_query_req {
    mach_msg_header_t header;
    uint32_t          flags;
} sui_msg_query_req_t;

typedef struct sui_msg_query_rep {
    mach_msg_header_t header;
    int32_t           status;
    uint32_t          item_count;
    int32_t           strip_x;
    int32_t           strip_w;
    int32_t           wifi_up;
    int32_t           audio_muted;
    float             audio_volume;
    char              clock_str[16];
    uint32_t          item_ids[SUI_MAX_CLIENT_ITEMS];
    int32_t           item_x[SUI_MAX_CLIENT_ITEMS];
    int32_t           item_w[SUI_MAX_CLIENT_ITEMS];
    char              item_titles[SUI_MAX_CLIENT_ITEMS][SUI_TITLE_MAX];
} sui_msg_query_rep_t;

typedef struct sui_msg_action_req {
    mach_msg_header_t header;
    uint32_t          action;
    uint32_t          arg1;
    int32_t           arg2;
    float             fval;
} sui_msg_action_req_t;

typedef struct sui_msg_action_rep {
    mach_msg_header_t header;
    int32_t           status;
    uint32_t          active_popover;
    int32_t           dark_mode;
    int32_t           audio_muted;
    float             audio_volume;
} sui_msg_action_rep_t;

typedef struct sui_msg_query_ex_rep {
    mach_msg_header_t header;
    int32_t           status;
    uint32_t          item_count;
    int32_t           strip_x;
    int32_t           strip_w;
    int32_t           dark_mode;
    uint32_t          active_popover;
    int32_t           wifi_up;
    int32_t           net_up;
    int32_t           wifi_rssi;
    int32_t           audio_muted;
    float             audio_volume;
    uint32_t          dead_reap_count;
    uint32_t          theme_change_count;
    uint32_t          audio_callback_count;
    char              clock_str[24];
    char              date_str[48];
    char              tz_str[32];
    char              ipv4_str[32];
    char              dns_str[64];
    char              wifi_ssid[48];
    uint32_t          item_ids[SUI_MAX_CLIENT_ITEMS];
    int32_t           item_x[SUI_MAX_CLIENT_ITEMS];
    int32_t           item_w[SUI_MAX_CLIENT_ITEMS];
    uint32_t          item_surface_ids[SUI_MAX_CLIENT_ITEMS];
    char              item_titles[SUI_MAX_CLIENT_ITEMS][SUI_TITLE_MAX];
} sui_msg_query_ex_rep_t;

/* Extended P7-T19 shell UX menu bar & mutual-exclusion opcodes (ABI-additive) */
#define SUI_MSG_QUERY_UX          62009

#define SUI_ACT_OPEN_MENU         8u   /* arg1 = top-level menu index (0=Apple, 1=App, 2..=File/Edit/...) */
#define SUI_ACT_SCRUB_MENU        9u   /* arg1 = top-level menu index (atomic hover-scrub switch) */
#define SUI_ACT_OPEN_SUBMENU      10u  /* arg1 = row index inside active menu */
#define SUI_ACT_DISMISS_ALL       11u  /* dismiss any open menu, submenu, and popover */

#define SUI_MAX_MENUBAR_TITLES    10

typedef struct sui_msg_query_ux_rep {
    mach_msg_header_t header;
    int32_t           status;
    int32_t           active_menu_idx;         /* -1 if closed */
    int32_t           active_submenu_row;      /* -1 if closed */
    uint32_t          active_popover;          /* SUI_POPOVER_* */
    uint32_t          open_surface_count;      /* strictly 0 or 1 */
    uint32_t          menu_switch_count;
    uint32_t          menu_flicker_order_outs; /* must remain 0 during scrub */
    uint32_t          dismiss_count;
    uint32_t          menubar_title_count;
    int32_t           menu_popup_x;
    int32_t           menu_popup_y;
    int32_t           menu_popup_w;
    int32_t           menu_popup_h;
    int32_t           submenu_popup_x;
    int32_t           submenu_popup_y;
    int32_t           submenu_popup_w;
    int32_t           submenu_popup_h;
    int32_t           menubar_x[SUI_MAX_MENUBAR_TITLES];
    int32_t           menubar_w[SUI_MAX_MENUBAR_TITLES];
    char              menubar_titles[SUI_MAX_MENUBAR_TITLES][32];
    char              active_menu_title[32];
} sui_msg_query_ux_rep_t;

#endif /* _EDEN_STATUSBAR_IPC_H_ */
