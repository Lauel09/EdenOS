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

#define SUI_MSG_ADD_ITEM       62001
#define SUI_MSG_UPDATE_ITEM    62002
#define SUI_MSG_REMOVE_ITEM    62003
#define SUI_MSG_QUERY          62004
#define SUI_MSG_ITEM_CLICKED   62010  /* Server -> Client callback port */

#define SUI_TITLE_MAX          48
#define SUI_MAX_CLIENT_ITEMS   16

typedef struct sui_msg_add_req {
    mach_msg_header_t          header;
    mach_msg_body_t            body;
    mach_msg_port_descriptor_t callback_port; /* send right to client's recv port */
    int32_t                    pid;
    float                      length;
    uint32_t                   visible;
    char                       title[SUI_TITLE_MAX];
} sui_msg_add_req_t;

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

#endif /* _EDEN_STATUSBAR_IPC_H_ */
