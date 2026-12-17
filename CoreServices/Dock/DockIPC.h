/* SPDX-License-Identifier: MPL-2.0
 * DockIPC.h -- Clean-room Mach IPC wire protocol between AppKit NSDockTile
 * clients and /System/Library/CoreServices/Dock.app (com.apple.dock.server).
 */
#ifndef _EDEN_DOCK_IPC_H_
#define _EDEN_DOCK_IPC_H_

#include <stdint.h>
#include <mach/mach.h>

#define EDEN_DOCK_SERVICE_NAME "com.apple.dock.server"

#define DOCK_MSG_SET_BADGE     61001
#define DOCK_MSG_QUERY         61002

#define DOCK_NAME_MAX          64
#define DOCK_BADGE_MAX         32

typedef struct dock_msg_set_badge_req {
    mach_msg_header_t header;
    int32_t           pid;
    uint32_t          flags;
    char              bundle_id[DOCK_NAME_MAX];
    char              app_name[DOCK_NAME_MAX];
    char              badge[DOCK_BADGE_MAX];
} dock_msg_set_badge_req_t;

typedef struct dock_msg_set_badge_rep {
    mach_msg_header_t header;
    int32_t           status;
    uint32_t          tile_count;
} dock_msg_set_badge_rep_t;

typedef struct dock_msg_query_req {
    mach_msg_header_t header;
    uint32_t          flags;
} dock_msg_query_req_t;

typedef struct dock_msg_query_rep {
    mach_msg_header_t header;
    int32_t           status;
    uint32_t          tile_count;
    uint32_t          running_count;
    uint32_t          minimized_count;
    int32_t           dock_x;
    int32_t           dock_y;
    int32_t           dock_w;
    int32_t           dock_h;
    int32_t           tile_centers_x[16];
    char              tile_names[16][32];
    char              tile_badges[16][16];
} dock_msg_query_rep_t;

#endif /* _EDEN_DOCK_IPC_H_ */
