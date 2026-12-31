/* SPDX-License-Identifier: MPL-2.0 */
/*
 * WPEViewEden — WPEView exporting 2x Retina BGRA8 IOSurface frames over UNIX socketpair().
 */

#ifndef WPE_VIEW_EDEN_H
#define WPE_VIEW_EDEN_H

#include "WPEBufferIOSurface.h"
#include <glib-object.h>
#include <mach/mach.h>
#include <stdint.h>
#include <wpe/wpe-platform.h>

G_BEGIN_DECLS

#define WPE_EDEN_FRAME_MAGIC 0x45444E46U /* 'EDNF' */
#define WPE_EDEN_FRAME_VERSION 1U
#define WPE_EDEN_FRAME_MACH_MSG_ID 0x45444E46 /* 'EDNF' */

typedef struct _WPEEdenFramePacket {
    uint32_t magic;
    uint32_t version;
    uint32_t surface_id;
    uint32_t width;
    uint32_t height;
    uint32_t bytes_per_row;
    uint32_t pixel_format;
    uint32_t scale_x100;
    uint64_t frame_seq;
    uint32_t n_damage_rects;
    uint32_t reserved;
} WPEEdenFramePacket;

typedef struct _WPEEdenFrameMachMsg {
    mach_msg_header_t header;
    mach_msg_body_t body;
    mach_msg_port_descriptor_t surface_port;
    WPEEdenFramePacket packet;
} WPEEdenFrameMachMsg;

#define WPE_TYPE_VIEW_EDEN (wpe_view_eden_get_type())
G_DECLARE_FINAL_TYPE(WPEViewEden, wpe_view_eden, WPE, VIEW_EDEN, WPEView)

int wpe_view_eden_get_peer_fd(WPEViewEden *view);

mach_port_t wpe_view_eden_get_mach_port(WPEViewEden *view);

WPEBufferIOSurface *wpe_view_eden_get_last_buffer(WPEViewEden *view);

uint64_t wpe_view_eden_get_frame_count(WPEViewEden *view);

G_END_DECLS

#endif /* WPE_VIEW_EDEN_H */
