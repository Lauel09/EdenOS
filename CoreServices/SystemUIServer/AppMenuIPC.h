/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * AppMenuIPC.h -- Standardized Mach IPC wire protocol between AppKit
 * ([NSApp mainMenu]) and SystemUIServer (com.apple.systemuiserver).
 *
 * Completely app-agnostic: every Cocoa/AppKit application publishes its live
 * NSMenu hierarchy for its PID; SystemUIServer renders the active PID's menu
 * bar & dropdowns, requests live validation on open, and dispatches item
 * activation back to the app's main thread.
 */
#ifndef _EDEN_APP_MENU_IPC_H_
#define _EDEN_APP_MENU_IPC_H_

#include <stdint.h>
#include <mach/mach.h>

/* Message IDs (replies = req + 100), sitting above StatusBarIPC (60101..60208) */
#define SUI_MSG_APP_MENU_PUBLISH 60301
#define SUI_MSG_APP_MENU_UNREGISTER 60302
#define SUI_MSG_APP_MENU_QUERY_TREE 60303

/* One-way callbacks from SystemUIServer -> AppKit callback port */
#define SUI_MSG_APP_MENU_ACTIVATE 60310
#define SUI_MSG_APP_MENU_WILL_OPEN 60311
#define SUI_MSG_APP_MENU_DID_CLOSE 60312

#define SUI_MENU_NODE_TITLE_MAX 128
#define SUI_MENU_NODE_KEY_MAX 16
#define SUI_MENU_APP_NAME_MAX 64
#define SUI_MENU_MAX_NODES 4096

/* sui_app_menu_node_t.flags */
#define SUI_MENU_NODE_SEPARATOR (1u << 0)
#define SUI_MENU_NODE_ENABLED (1u << 1)
#define SUI_MENU_NODE_HIDDEN (1u << 2)
#define SUI_MENU_NODE_HAS_SUBMENU (1u << 3)
#define SUI_MENU_NODE_SECTION_HDR (1u << 4)
#define SUI_MENU_NODE_ALTERNATE (1u << 5)

/* Key modifier mask bits (matching NSEventModifierFlags) */
#define SUI_MENU_MOD_SHIFT (1u << 17)
#define SUI_MENU_MOD_CONTROL (1u << 18)
#define SUI_MENU_MOD_OPTION (1u << 19)
#define SUI_MENU_MOD_COMMAND (1u << 20)

typedef struct sui_app_menu_node {
    uint32_t uid;             /* App-assigned unique ID for activation & willOpen */
    int32_t parent_idx;       /* -1 for top-level bar menus; parent node index for children */
    int32_t first_child_idx;  /* -1 if none */
    int32_t next_sibling_idx; /* -1 if last */
    uint32_t flags;           /* SUI_MENU_NODE_* */
    int32_t state;            /* 0=off, 1=on (checkmark), -1=mixed (dash) */
    uint32_t key_mod_mask;    /* SUI_MENU_MOD_* */
    uint32_t indentation;     /* indentationLevel */
    char title[SUI_MENU_NODE_TITLE_MAX];
    char key_equiv[SUI_MENU_NODE_KEY_MAX];
} sui_app_menu_node_t;

/* AppKit -> SystemUIServer: publish full mainMenu tree for pid (complex msg: port + OOL) */
typedef struct sui_msg_app_menu_publish_req {
    mach_msg_header_t header;
    mach_msg_body_t body;
    mach_msg_port_descriptor_t callback_port;
    mach_msg_ool_descriptor_t nodes_ool;
    int32_t pid;
    uint32_t generation;
    uint32_t node_count;
    uint32_t reserved;
    char app_name[SUI_MENU_APP_NAME_MAX];
} sui_msg_app_menu_publish_req_t;

typedef struct sui_msg_app_menu_publish_rep {
    mach_msg_header_t header;
    int32_t status;
    uint32_t generation;
} sui_msg_app_menu_publish_rep_t;

/* AppKit -> SystemUIServer: unregister menu tree on app termination */
typedef struct sui_msg_app_menu_unreg_req {
    mach_msg_header_t header;
    int32_t pid;
} sui_msg_app_menu_unreg_req_t;

typedef struct sui_msg_app_menu_unreg_rep {
    mach_msg_header_t header;
    int32_t status;
} sui_msg_app_menu_unreg_rep_t;

/* Client/Test -> SystemUIServer: query active app's published menu tree */
typedef struct sui_msg_app_menu_query_req {
    mach_msg_header_t header;
    int32_t pid; /* 0 = currently active app */
} sui_msg_app_menu_query_req_t;

typedef struct sui_msg_app_menu_query_rep {
    mach_msg_header_t header;
    mach_msg_body_t body;
    mach_msg_ool_descriptor_t nodes_ool;
    int32_t status;
    int32_t active_pid;
    uint32_t generation;
    uint32_t node_count;
    char app_name[SUI_MENU_APP_NAME_MAX];
} sui_msg_app_menu_query_rep_t;

/* SystemUIServer -> AppKit: activate menu item on main thread */
typedef struct sui_msg_app_menu_activate {
    mach_msg_header_t header;
    uint32_t item_uid;
    uint32_t generation;
} sui_msg_app_menu_activate_t;

/* SystemUIServer -> AppKit: menu/submenu about to open (validate & refresh) */
typedef struct sui_msg_app_menu_will_open {
    mach_msg_header_t header;
    uint32_t menu_uid;
    uint32_t generation;
} sui_msg_app_menu_will_open_t;

/* SystemUIServer -> AppKit: menu/submenu closed (paired 1:1 with willOpen) */
typedef struct sui_msg_app_menu_did_close {
    mach_msg_header_t header;
    uint32_t menu_uid;
    uint32_t generation;
} sui_msg_app_menu_did_close_t;

#endif /* _EDEN_APP_MENU_IPC_H_ */
