/* SPDX-License-Identifier: MPL-2.0
 * CARenderServerCore.h -- Minimal CARenderServer compositor & display
 * presentation engine hosted inside SkyLightServer (com.apple.CARenderServer).
 * CANON Phase 4D + Desktop GUI Basics.
 */
#ifndef _CA_RENDER_SERVER_CORE_H_
#define _CA_RENDER_SERVER_CORE_H_

#include <stddef.h>
#include <stdint.h>
#include <mach/mach.h>
#include <IOSurface/IOSurfaceRef.h>
#include "CARenderProto.h"

typedef struct ca_window_snapshot {
    uint32_t wid;
    int32_t x, y, w, h;
    int32_t level;
    uint64_t z_order;
    float alpha;
    int opaque;
    int titled;
    int focused;
    char title[CA_TITLE_MAX];
    IOSurfaceRef surface; /* retained by collector, released by compositor */
} ca_window_snapshot_t;

typedef struct ca_desktop_snapshot {
    int session_ready;
    int cursor_visible;
    int32_t cursor_x;
    int32_t cursor_y;
    uint32_t focused_wid;
    char active_title[CA_TITLE_MAX];
} ca_desktop_snapshot_t;

/* Implemented by SkyLightServer.c: snapshots visible windows sorted back-to-front. */
size_t sls_collect_visible_windows(ca_window_snapshot_t *out, size_t max_count);

/* Implemented by SkyLightServer.c: snapshots cursor & desktop session state. */
void sls_get_desktop_snapshot(ca_desktop_snapshot_t *out);

/* Query runtime-discovered display size (returns 0,0 if display unavailable). */
void ca_render_server_get_display_size(uint32_t *out_w, uint32_t *out_h);

/* Composite desktop wallpaper, titled windows + chrome, CARenderServer contexts,
 * top 26px menu bar, and alpha-blended mouse cursor, then present to /dev/fb. */
int ca_render_server_composite_and_present(uint32_t *out_present_seq,
                                           uint32_t *out_crc,
                                           uint32_t *out_disp_w,
                                           uint32_t *out_disp_h);

/* Returns 1 if msg->msgh_id was handled by CARenderServerCore, 0 otherwise. */
int ca_render_server_dispatch(mach_msg_header_t *h);

/* Initialize display probe (runtime /dev/fb discovery; no hardcoded geometry). */
void ca_render_server_init(void);

#endif /* _CA_RENDER_SERVER_CORE_H_ */
