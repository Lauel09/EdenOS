/* SPDX-License-Identifier: MPL-2.0
 *
 * HB-P7-compositor-soak-probe.m -- P7-T22 500-Frame Multi-Window Compositor,
 * Backdrop Blur & GPU Soak Probe (arm64 HVF + amd64 TCG).
 *
 * Exercises all live SkyLightServer desktop paths simultaneously over >= 500
 * consecutive composited frames:
 *   - 4 overlapping client windows (opaque app + frosted Sidebar, Popover, HUD)
 *   - Continuous live window drag + 8-edge/corner live resize (IOSurface realloc)
 *   - Z-order focus cycling, minimize-to-Dock + restore cycles
 *   - Light <-> Dark appearance toggles mid-soak
 *   - Cmd+Tab HUD open/close cycles
 *   - Rapid client connect/create/destroy + abrupt SIGKILL teardown (MACH_NOTIFY_DEAD_NAME)
 *   - Quantitative leak, RSS, Mach port, dirty-rect, and frame-pacing telemetry
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <IOSurface/IOSurface.h>
#include <SkyLight/SkyLight.h>
#include <SkyLightServer/CARenderProto.h>

#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach/task_info.h>
#include <servers/bootstrap.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct {
    CGSWindowID  wid;
    IOSurfaceRef surf;
    int          x, y, w, h;
    int          titled;
    int32_t      material;
    int          kind; /* 0=opaque, 1=sidebar, 2=popover, 3=hud */
    const char  *title;
} SoakWin;

static mach_port_t g_ca_port = MACH_PORT_NULL;

static mach_port_t lookup_ca_port(void)
{
    if (g_ca_port != MACH_PORT_NULL)
        return g_ca_port;
    mach_port_t bp = MACH_PORT_NULL;
    if (task_get_bootstrap_port(mach_task_self(), &bp) != KERN_SUCCESS)
        return MACH_PORT_NULL;
    mach_port_t p = MACH_PORT_NULL;
    if (bootstrap_look_up(bp, CA_RENDER_SERVICE_NAME, &p) != KERN_SUCCESS) {
        if (bootstrap_look_up(bp, "com.apple.windowserver.active", &p) != KERN_SUCCESS)
            return MACH_PORT_NULL;
    }
    g_ca_port = p;
    return p;
}

static int ca_query_stats(ca_msg_comp_stats_rep_t *out)
{
    mach_port_t ca = lookup_ca_port();
    if (ca == MACH_PORT_NULL)
        return -1;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    ca_msg_comp_stats_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = ca;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_COMP_STATS;

    union {
        ca_msg_comp_stats_rep_t rep;
        unsigned char           raw[sizeof(ca_msg_comp_stats_rep_t) + 64];
    } r;
    memset(&r, 0, sizeof(r));
    kern_return_t kr = mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                sizeof(req), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
    if (kr == KERN_SUCCESS) {
        kr = mach_msg(&r.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                      0, sizeof(r), reply, 2000, MACH_PORT_NULL);
    }
    mach_port_mod_refs(mach_task_self(), reply, MACH_PORT_RIGHT_RECEIVE, -1);
    if (kr != KERN_SUCCESS)
        return -1;
    *out = r.rep;
    return 0;
}

static int ca_set_surface(uint32_t wid, IOSurfaceRef surf)
{
    mach_port_t ca = lookup_ca_port();
    if (ca == MACH_PORT_NULL || surf == NULL)
        return -1;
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
    req.header.msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_COPY_SEND,
                                              MACH_MSG_TYPE_MAKE_SEND_ONCE,
                                              0, MACH_MSGH_BITS_COMPLEX);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = ca;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_SET_SURFACE;
    req.body.msgh_descriptor_count = 1;
    req.surface_port.name = sport;
    req.surface_port.disposition = MACH_MSG_TYPE_COPY_SEND;
    req.surface_port.type = MACH_MSG_PORT_DESCRIPTOR;
    req.wid = wid;

    union {
        ca_msg_win_rep_t rep;
        unsigned char    raw[sizeof(ca_msg_win_rep_t) + 64];
    } r;
    memset(&r, 0, sizeof(r));
    kern_return_t kr = mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                sizeof(req), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
    if (kr == KERN_SUCCESS) {
        kr = mach_msg(&r.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                      0, sizeof(r), reply, 2000, MACH_PORT_NULL);
    }
    mach_port_deallocate(mach_task_self(), sport);
    mach_port_mod_refs(mach_task_self(), reply, MACH_PORT_RIGHT_RECEIVE, -1);
    return (kr == KERN_SUCCESS && r.rep.status == 0) ? 0 : -1;
}

static int ca_set_title(uint32_t wid, int titled, const char *title)
{
    mach_port_t ca = lookup_ca_port();
    if (ca == MACH_PORT_NULL)
        return -1;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    ca_msg_win_set_title_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = ca;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_SET_TITLE;
    req.wid = wid;
    req.titled = (uint32_t)titled;
    if (title != NULL)
        strlcpy(req.title, title, sizeof(req.title));

    union {
        ca_msg_win_rep_t rep;
        unsigned char    raw[sizeof(ca_msg_win_rep_t) + 64];
    } r;
    memset(&r, 0, sizeof(r));
    kern_return_t kr = mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                sizeof(req), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
    if (kr == KERN_SUCCESS) {
        kr = mach_msg(&r.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                      0, sizeof(r), reply, 2000, MACH_PORT_NULL);
    }
    mach_port_mod_refs(mach_task_self(), reply, MACH_PORT_RIGHT_RECEIVE, -1);
    return (kr == KERN_SUCCESS) ? 0 : -1;
}

static int ca_set_attrs(uint32_t wid, float alpha, int32_t level, uint32_t opaque)
{
    mach_port_t ca = lookup_ca_port();
    if (ca == MACH_PORT_NULL)
        return -1;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    ca_msg_win_set_attrs_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = ca;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_SET_ATTRS;
    req.wid = wid;
    req.mask = 0x7u;
    req.alpha = alpha;
    req.level = level;
    req.opaque = opaque;

    union {
        ca_msg_win_rep_t rep;
        unsigned char    raw[sizeof(ca_msg_win_rep_t) + 64];
    } r;
    memset(&r, 0, sizeof(r));
    kern_return_t kr = mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                sizeof(req), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
    if (kr == KERN_SUCCESS) {
        kr = mach_msg(&r.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                      0, sizeof(r), reply, 2000, MACH_PORT_NULL);
    }
    mach_port_mod_refs(mach_task_self(), reply, MACH_PORT_RIGHT_RECEIVE, -1);
    return (kr == KERN_SUCCESS) ? 0 : -1;
}

static int ca_win_flush(uint32_t wid, int dx, int dy, int dw, int dh)
{
    mach_port_t ca = lookup_ca_port();
    if (ca == MACH_PORT_NULL)
        return -1;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    ca_msg_win_flush_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = ca;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_FLUSH;
    req.wid = wid;
    req.dirty_x = dx;
    req.dirty_y = dy;
    req.dirty_w = dw;
    req.dirty_h = dh;

    union {
        ca_msg_win_rep_t rep;
        unsigned char    raw[sizeof(ca_msg_win_rep_t) + 64];
    } r;
    memset(&r, 0, sizeof(r));
    kern_return_t kr = mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                sizeof(req), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
    if (kr == KERN_SUCCESS) {
        kr = mach_msg(&r.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                      0, sizeof(r), reply, 2000, MACH_PORT_NULL);
    }
    mach_port_mod_refs(mach_task_self(), reply, MACH_PORT_RIGHT_RECEIVE, -1);
    return (kr == KERN_SUCCESS) ? 0 : -1;
}

static int ca_wm_action(uint32_t wid, uint32_t action, int32_t x, int32_t y,
                        int32_t w, int32_t h, const char *text)
{
    mach_port_t ca = lookup_ca_port();
    if (ca == MACH_PORT_NULL)
        return -1;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    ca_msg_wm_action_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = ca;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_WM_ACTION;
    req.wid = wid;
    req.action = action;
    req.x = x;
    req.y = y;
    req.w = w;
    req.h = h;
    if (text != NULL)
        strlcpy(req.text, text, sizeof(req.text));

    union {
        ca_msg_win_rep_t rep;
        unsigned char    raw[sizeof(ca_msg_win_rep_t) + 64];
    } r;
    memset(&r, 0, sizeof(r));
    kern_return_t kr = mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                sizeof(req), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
    if (kr == KERN_SUCCESS) {
        kr = mach_msg(&r.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                      0, sizeof(r), reply, 2000, MACH_PORT_NULL);
    }
    mach_port_mod_refs(mach_task_self(), reply, MACH_PORT_RIGHT_RECEIVE, -1);
    return (kr == KERN_SUCCESS) ? 0 : -1;
}

static void query_ws_proc_metrics(pid_t ws_pid, int *out_ports, uint64_t *out_rss_kb)
{
    *out_ports = -1;
    *out_rss_kb = 0;
    if (ws_pid <= 0)
        return;

    mach_port_t task = MACH_PORT_NULL;
    if (task_for_pid(mach_task_self(), ws_pid, &task) == KERN_SUCCESS && task != MACH_PORT_NULL) {
        mach_port_name_array_t names = NULL;
        mach_msg_type_number_t ncnt = 0;
        mach_port_type_array_t types = NULL;
        mach_msg_type_number_t tcnt = 0;
        if (mach_port_names(task, &names, &ncnt, &types, &tcnt) == KERN_SUCCESS) {
            *out_ports = (int)ncnt;
            if (names != NULL)
                vm_deallocate(mach_task_self(), (vm_address_t)names, ncnt * sizeof(*names));
            if (types != NULL)
                vm_deallocate(mach_task_self(), (vm_address_t)types, tcnt * sizeof(*types));
        }
        mach_task_basic_info_data_t info;
        mach_msg_type_number_t icnt = MACH_TASK_BASIC_INFO_COUNT;
        if (task_info(task, MACH_TASK_BASIC_INFO, (task_info_t)&info, &icnt) == KERN_SUCCESS) {
            *out_rss_kb = (uint64_t)(info.resident_size / 1024ULL);
        }
        mach_port_deallocate(mach_task_self(), task);
    }
}

static IOSurfaceRef create_surface(int w, int h)
{
    int bpe = 4;
    int bpr = w * bpe;
    int alloc_sz = bpr * h;
    int pixfmt = 'BGRA';
    CFStringRef keys[5] = {
        kIOSurfaceWidth,
        kIOSurfaceHeight,
        kIOSurfaceBytesPerElement,
        kIOSurfaceBytesPerRow,
        kIOSurfacePixelFormat
    };
    CFNumberRef vals[5] = {
        CFNumberCreate(NULL, kCFNumberIntType, &w),
        CFNumberCreate(NULL, kCFNumberIntType, &h),
        CFNumberCreate(NULL, kCFNumberIntType, &bpe),
        CFNumberCreate(NULL, kCFNumberIntType, &bpr),
        CFNumberCreate(NULL, kCFNumberIntType, &pixfmt)
    };
    (void)alloc_sz;
    CFDictionaryRef props = CFDictionaryCreate(NULL, (const void **)keys,
                                               (const void **)vals, 5,
                                               &kCFTypeDictionaryKeyCallBacks,
                                               &kCFTypeDictionaryValueCallBacks);
    IOSurfaceRef s = IOSurfaceCreate(props);
    CFRelease(props);
    for (int i = 0; i < 5; i++)
        CFRelease(vals[i]);
    return s;
}

static void render_window_surface(IOSurfaceRef surf, int kind, int dark, uint32_t frame_idx)
{
    if (surf == NULL)
        return;
    IOSurfaceLock(surf, 0, NULL);
    int w = (int)IOSurfaceGetWidth(surf);
    int h = (int)IOSurfaceGetHeight(surf);
    size_t bpr = IOSurfaceGetBytesPerRow(surf);
    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(surf);
    if (base == NULL || w <= 0 || h <= 0) {
        IOSurfaceUnlock(surf, 0, NULL);
        return;
    }

    if (kind == 0) {
        /* Opaque app window: crisp light/dark surface with sidebar + header + animated progress bar */
        uint8_t bg_r = dark ? 28 : 246, bg_g = dark ? 30 : 247, bg_b = dark ? 36 : 250;
        uint8_t sb_r = dark ? 38 : 234, sb_g = dark ? 40 : 237, sb_b = dark ? 48 : 242;
        uint8_t card_r = dark ? 46 : 255, card_g = dark ? 49 : 255, card_b = dark ? 58 : 255;
        int sb_w = (w > 160) ? 116 : (w / 3);
        int prog_w = (int)((frame_idx * 3u) % (uint32_t)(w > sb_w + 48 ? w - sb_w - 48 : 32));
        for (int y = 0; y < h; y++) {
            uint8_t *row = base + (size_t)y * bpr;
            for (int x = 0; x < w; x++) {
                uint8_t r = bg_r, g = bg_g, b = bg_b;
                if (x < sb_w) {
                    r = sb_r; g = sb_g; b = sb_b;
                    if (x == sb_w - 1) {
                        r = dark ? 58 : 210; g = dark ? 60 : 214; b = dark ? 68 : 220;
                    } else if (x >= 14 && x < sb_w - 14 && ((y >= 24 && y < 44) || (y >= 54 && y < 74))) {
                        /* Accent pill in sidebar */
                        if (y < 44) { r = 10; g = 132; b = 255; }
                        else { r = dark ? 56 : 220; g = dark ? 58 : 224; b = dark ? 68 : 232; }
                    }
                } else if (x >= sb_w + 18 && x < w - 18 && y >= 22 && y < h - 54) {
                    r = card_r; g = card_g; b = card_b;
                    /* Subtle color bar chart inside card */
                    int cx = x - (sb_w + 34);
                    int cy = y - 40;
                    if (cx >= 0 && cy >= 0 && cy < 96 && (cx % 28) < 18) {
                        int bar_i = cx / 28;
                        int bar_h = 24 + ((bar_i * 19 + (int)(frame_idx % 20)) % 68);
                        if (cy >= 96 - bar_h) {
                            r = (bar_i & 1) ? 52 : 10;
                            g = (bar_i & 1) ? 199 : 132;
                            b = (bar_i & 1) ? 89 : 255;
                        }
                    }
                } else if (x >= sb_w + 18 && x < w - 18 && y >= h - 34 && y < h - 22) {
                    if (x < sb_w + 18 + prog_w) {
                        r = 10; g = 132; b = 255;
                    } else {
                        r = dark ? 56 : 218; g = dark ? 58 : 222; b = dark ? 68 : 228;
                    }
                }
                row[x * 4 + 0] = b;
                row[x * 4 + 1] = g;
                row[x * 4 + 2] = r;
                row[x * 4 + 3] = 255;
            }
        }
    } else {
        /* Translucent frosted window (Sidebar / Popover / HUD): premultiplied BGRA
         * with low base alpha so real SkyLightServer backdrop blur shines through,
         * plus crisp opaque UI badges and dividers. */
        uint8_t accent_r = (kind == 1) ? 94 : (kind == 2 ? 255 : 48);
        uint8_t accent_g = (kind == 1) ? 92 : (kind == 2 ? 159 : 209);
        uint8_t accent_b = (kind == 1) ? 230 : (kind == 2 ? 10 : 88);
        int pulse = (int)(frame_idx % 40u);
        for (int y = 0; y < h; y++) {
            uint8_t *row = base + (size_t)y * bpr;
            for (int x = 0; x < w; x++) {
                uint8_t a = 0, r = 0, g = 0, b = 0;
                if (x >= 16 && x < w - 16 && y >= 18 && y < 44) {
                    /* Header pill */
                    a = 210;
                    r = (uint8_t)((accent_r * a) / 255);
                    g = (uint8_t)((accent_g * a) / 255);
                    b = (uint8_t)((accent_b * a) / 255);
                } else if (x >= 16 && x < w - 16 &&
                           ((y >= 62 && y < 86) || (y >= 98 && y < 122) || (y >= 134 && y < 158))) {
                    /* Subtle glass list rows */
                    a = dark ? 44 : 56;
                    uint8_t c = dark ? 230 : 255;
                    if (x >= 22 && x < 34 + (pulse / 4) && y >= 68 && y < 80) {
                        a = 225;
                        r = (uint8_t)((accent_r * a) / 255);
                        g = (uint8_t)((accent_g * a) / 255);
                        b = (uint8_t)((accent_b * a) / 255);
                    } else {
                        r = (uint8_t)((c * a) / 255);
                        g = (uint8_t)((c * a) / 255);
                        b = (uint8_t)((c * a) / 255);
                    }
                }
                row[x * 4 + 0] = b;
                row[x * 4 + 1] = g;
                row[x * 4 + 2] = r;
                row[x * 4 + 3] = a;
            }
        }
    }
    IOSurfaceUnlock(surf, 0, NULL);
}

static int create_soak_window(CGSConnectionID cid, SoakWin *sw, int dark)
{
    CGRect rect = CGRectMake(sw->x, sw->y, sw->w, sw->h);
    CGSRegionRef rgn = NULL;
    SLSNewRegionWithRect(&rect, &rgn);
    CGSWindowID wid = 0;
    int err = SLSNewWindow(cid, 2, (float)sw->x, (float)sw->y, rgn, &wid);
    if (rgn != NULL)
        CFRelease(rgn);
    if (err != 0 || wid == 0)
        return -1;
    sw->wid = wid;
    sw->surf = create_surface(sw->w, sw->h);
    if (sw->surf == NULL)
        return -1;
    render_window_surface(sw->surf, sw->kind, dark, 0);
    ca_set_title(wid, sw->titled, sw->title);
    ca_set_attrs(wid, 1.0f, 0, sw->kind == 0 ? 1u : 0u);
    if (sw->material != SLBackdropMaterialNone) {
        float cr = (sw->kind == 2) ? 12.0f : 10.0f;
        SLSWindowSetBackdropMaterial(cid, wid, sw->material, SLBackdropAppearanceAuto,
                                     -1.0f, cr, -1.0f);
    }
    ca_set_surface(wid, sw->surf);
    SLSOrderWindow(cid, wid, kCGSOrderAbove, 0);
    ca_win_flush(wid, 0, 0, sw->w, sw->h);
    return 0;
}

static void resize_soak_window(CGSConnectionID cid, SoakWin *sw,
                               int nx, int ny, int nw, int nh,
                               int dark, uint32_t frame_idx)
{
    if (nw < 200) nw = 200;
    if (nh < 140) nh = 140;
    if (nw > 560) nw = 560;
    if (nh > 400) nh = 400;
    if (nx < 30) nx = 30;
    if (ny < 56) ny = 56;
    if (nx + nw > 1240) nx = 1240 - nw;
    if (ny + nh > 710) ny = 710 - nh;

    IOSurfaceRef nsurf = create_surface(nw, nh);
    if (nsurf == NULL)
        return;
    render_window_surface(nsurf, sw->kind, dark, frame_idx);

    sw->x = nx;
    sw->y = ny;
    sw->w = nw;
    sw->h = nh;

    CGRect rect = CGRectMake(nx, ny, nw, nh);
    CGSRegionRef rgn = NULL;
    SLSNewRegionWithRect(&rect, &rgn);
    SLSSetWindowShape(cid, sw->wid, (float)nx, (float)ny, rgn);
    if (rgn != NULL)
        CFRelease(rgn);
    ca_wm_action(sw->wid, CA_WM_ACT_RESIZE, nx, ny, nw, nh, NULL);
    ca_set_surface(sw->wid, nsurf);
    if (sw->surf != NULL)
        CFRelease(sw->surf);
    sw->surf = nsurf;
    ca_win_flush(sw->wid, 0, 0, nw, nh);
}

static int run_churn_child_main(int abrupt_sigkill)
{
    CGSConnectionID ccid = SLSMainConnectionID();
    if (ccid == 0)
        return 1;
    SoakWin tw[2];
    memset(tw, 0, sizeof(tw));
    tw[0] = (SoakWin){ 0, NULL, 900, 420, 220, 150, 1, SLBackdropMaterialNone, 0, "Ephemeral App" };
    tw[1] = (SoakWin){ 0, NULL, 940, 460, 200, 130, 0, SLBackdropMaterialPopover, 2, "Ephemeral Pop" };
    create_soak_window(ccid, &tw[0], 0);
    create_soak_window(ccid, &tw[1], 0);
    char b = 'R';
    (void)write(3, &b, 1);
    close(3);
    if (abrupt_sigkill) {
        /* Wait to be SIGKILL'd by parent to stress MACH_NOTIFY_DEAD_NAME */
        for (;;)
            pause();
    } else {
        usleep(25000);
        for (int i = 0; i < 2; i++) {
            if (tw[i].wid != 0)
                SLSReleaseWindow(ccid, tw[i].wid);
            if (tw[i].surf != NULL)
                CFRelease(tw[i].surf);
        }
        return 0;
    }
}

static void run_churn_child(const char *self_exe, int abrupt_sigkill)
{
    int pfd[2];
    if (pipe(pfd) != 0)
        return;
    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        return;
    }
    if (pid == 0) {
        close(pfd[0]);
        if (pfd[1] != 3) {
            dup2(pfd[1], 3);
            close(pfd[1]);
        }
        execl(self_exe, self_exe, "--churn-child", abrupt_sigkill ? "kill" : "clean", (char *)NULL);
        _exit(127);
    }
    close(pfd[1]);
    char b = 0;
    (void)read(pfd[0], &b, 1);
    close(pfd[0]);
    usleep(35000);
    if (abrupt_sigkill)
        kill(pid, SIGKILL);
    int st = 0;
    (void)waitpid(pid, &st, 0);
    /* Give SkyLightServer cleanup_thread_main time to reap DEAD_NAME */
    usleep(60000);
}

static int cmp_u64(const void *a, const void *b)
{
    uint64_t va = *(const uint64_t *)a;
    uint64_t vb = *(const uint64_t *)b;
    return (va < vb) ? -1 : (va > vb ? 1 : 0);
}

static void wait_for_next_frame(uint64_t prev_frames, ca_msg_comp_stats_rep_t *st_out)
{
    for (int tries = 0; tries < 25; tries++) {
        if (ca_query_stats(st_out) == 0 && st_out->frames_total > prev_frames)
            return;
        usleep(4000);
    }
    (void)ca_query_stats(st_out);
}

int main(int argc, char **argv)
{
    int mode_stats = 0;
    int target_frames = 520;
    pid_t ws_pid = 0;
    const char *mid_gate = NULL;
    const char *churn_mode = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--stats") == 0) {
            mode_stats = 1;
        } else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            target_frames = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--ws-pid") == 0 && i + 1 < argc) {
            ws_pid = (pid_t)atoi(argv[++i]);
        } else if (strcmp(argv[i], "--mid-gate") == 0 && i + 1 < argc) {
            mid_gate = argv[++i];
        } else if (strcmp(argv[i], "--churn-child") == 0 && i + 1 < argc) {
            churn_mode = argv[++i];
        }
    }

    if (churn_mode != NULL)
        return run_churn_child_main(strcmp(churn_mode, "kill") == 0 ? 1 : 0);

    if (mode_stats) {
        ca_msg_comp_stats_rep_t st;
        memset(&st, 0, sizeof(st));
        if (ca_query_stats(&st) != 0) {
            fprintf(stderr, "SOAK_STATS_ERR\n");
            return 1;
        }
        int ws_ports = -1;
        uint64_t ws_rss_kb = 0;
        query_ws_proc_metrics(ws_pid, &ws_ports, &ws_rss_kb);
        printf("SOAK_STATS frames=%llu p99_us=%llu last_us=%llu max_dirty=%u full_flushes=%llu "
               "active_windows=%u active_surfaces=%u dead_cleanups=%u last_teardown_us=%llu "
               "dark_mode=%u ws_ports=%d ws_rss_kb=%llu\n",
               (unsigned long long)st.frames_total,
               (unsigned long long)st.p99_us,
               (unsigned long long)st.last_frame_us,
               st.max_dirty_rects,
               (unsigned long long)st.full_flushes,
               st.active_windows,
               st.active_surfaces,
               st.dead_cleanups,
               (unsigned long long)st.last_teardown_us,
               st.dark_mode,
               ws_ports,
               (unsigned long long)ws_rss_kb);
        fflush(stdout);
        return 0;
    }

    CGSConnectionID cid = SLSMainConnectionID();
    if (cid == 0) {
        fprintf(stderr, "SOAK_ERR: SLSMainConnectionID failed\n");
        return 1;
    }

    /* Start in Light mode */
    int dark = 0;
    ca_wm_action(0, CA_WM_ACT_SET_APPEARANCE, 0, 0, 0, 0, NULL);
    usleep(50000);

    SoakWin wins[4] = {
        { 0, NULL,  76,  86, 460, 320, 1, SLBackdropMaterialNone,      0, "Soak Studio — Canvas" },
        { 0, NULL, 250, 146, 380, 280, 1, SLBackdropMaterialSidebar,   1, "Inspector — Frosted"  },
        { 0, NULL, 520, 210, 320, 210, 0, SLBackdropMaterialPopover,   2, "Popover"              },
        { 0, NULL, 680, 118, 360, 220, 1, SLBackdropMaterialHUDWindow, 3, "HUD — Telemetry"      }
    };

    for (int i = 0; i < 4; i++) {
        if (create_soak_window(cid, &wins[i], dark) != 0) {
            fprintf(stderr, "SOAK_ERR: failed to create window %d\n", i);
            return 1;
        }
    }
    ca_wm_action(wins[3].wid, CA_WM_ACT_FOCUS, 0, 0, 0, 0, NULL);
    usleep(60000);

    ca_msg_comp_stats_rep_t st0;
    memset(&st0, 0, sizeof(st0));
    if (ca_query_stats(&st0) != 0) {
        fprintf(stderr, "SOAK_ERR: initial CA_MSG_COMP_STATS failed\n");
        return 1;
    }
    uint64_t start_frames = st0.frames_total;
    uint64_t prev_frames = start_frames;

    size_t max_samples = (size_t)target_frames + 256u;
    uint64_t *samples_us = calloc(max_samples, sizeof(uint64_t));
    size_t nsamples = 0;

    int snap50_done = 0;
    int mid_done = 0;
    int resizes = 0;
    int sigkills = 0;
    int clean_churns = 0;
    int appearance_toggles = 0;
    int min_cycles = 0;
    int hud_cycles = 0;
    int minimized_active = 0;
    uint64_t minimized_until_frame = 0;
    int hud_active = 0;
    uint64_t hud_until_frame = 0;

    const uint64_t min_milestones[3]    = { 95, 200, 365 };
    const uint64_t app_milestones[4]    = { 135, 225, 330, 430 };
    const uint64_t hud_milestones[3]    = { 115, 295, 415 };
    const uint64_t churn_milestones[4]  = { 75, 160, 310, 400 };
    const int      churn_sigkill[4]     = { 0, 1, 0, 1 };
    int min_idx = 0, app_idx = 0, hud_idx = 0, churn_idx = 0;

    /* 8-edge/corner resize deltas: N, S, E, W, NE, NW, SE, SW */
    const int edge_dx[8] = {  0,  0,  0, -16,   0, -16,   0, -16 };
    const int edge_dy[8] = { -12, 0,  0,   0, -12, -12,   0,   0 };
    const int edge_dw[8] = {  0,  0, 16,  16,  16,  16,  16,  16 };
    const int edge_dh[8] = { 12, 12,  0,   0,  12,  12,  12,  12 };

    int iter = 0;
    ca_msg_comp_stats_rep_t st;
    memset(&st, 0, sizeof(st));

    while (iter < target_frames * 3) {
        iter++;
        uint64_t done_frames = (prev_frames >= start_frames) ? (prev_frames - start_frames) : 0;
        if (done_frames >= (uint64_t)target_frames && !minimized_active && !hud_active &&
            min_idx >= 3 && app_idx >= 4 && hud_idx >= 3 && churn_idx >= 4)
            break;

        /* 1. Continuous live window drag on Window 0 (opaque) & Window 2 (frosted popover) */
        int phase = iter % 60;
        int dx0 = (phase < 30) ? (phase * 4) : ((60 - phase) * 4);
        int dy0 = (phase < 30) ? (phase * 2) : ((60 - phase) * 2);
        wins[0].x = 64 + dx0;
        wins[0].y = 82 + dy0;
        CGPoint p0 = CGPointMake(wins[0].x, wins[0].y);
        SLSMoveWindow(cid, wins[0].wid, &p0);

        int dx2 = (phase < 30) ? -(phase * 3) : -((60 - phase) * 3);
        wins[2].x = 560 + dx2;
        wins[2].y = 220 + ((iter % 24) < 12 ? (iter % 12) * 3 : (24 - (iter % 24)) * 3);
        CGPoint p2 = CGPointMake(wins[2].x, wins[2].y);
        SLSMoveWindow(cid, wins[2].wid, &p2);

        /* 2. 8-edge/corner live resize with IOSurface reallocation every 2 iterations */
        if ((iter % 2) == 0 && !minimized_active) {
            int e = (resizes) & 7;
            int sign = ((resizes / 8) & 1) ? -1 : 1;
            SoakWin *rw = &wins[1];
            resize_soak_window(cid, rw,
                               rw->x + sign * edge_dx[e],
                               rw->y + sign * edge_dy[e],
                               rw->w + sign * edge_dw[e],
                               rw->h + sign * edge_dh[e],
                               dark, (uint32_t)iter);
            resizes++;
        }

        /* 3. Z-order focus cycling every 12 iterations */
        if ((iter % 12) == 0 && !minimized_active && !hud_active) {
            int fi = (iter / 12) & 3;
            SLSOrderWindow(cid, wins[fi].wid, kCGSOrderAbove, 0);
            ca_wm_action(wins[fi].wid, CA_WM_ACT_FOCUS, 0, 0, 0, 0, NULL);
        }

        /* 4. Minimize-to-Dock + restore cycles */
        if (!minimized_active && !hud_active && min_idx < 3 && done_frames >= min_milestones[min_idx]) {
            ca_wm_action(wins[3].wid, CA_WM_ACT_MINIMIZE, 0, 0, 0, 0, NULL);
            minimized_active = 1;
            minimized_until_frame = done_frames + 14;
            min_idx++;
        } else if (minimized_active && done_frames >= minimized_until_frame) {
            ca_wm_action(wins[3].wid, CA_WM_ACT_DEMINIATURIZE, 0, 0, 0, 0, NULL);
            minimized_active = 0;
            min_cycles++;
        }

        /* 5. Light <-> Dark appearance toggles mid-soak */
        if (app_idx < 4 && done_frames >= app_milestones[app_idx]) {
            dark = !dark;
            ca_wm_action(0, CA_WM_ACT_SET_APPEARANCE, dark, 0, 0, 0, NULL);
            for (int i = 0; i < 4; i++) {
                render_window_surface(wins[i].surf, wins[i].kind, dark, (uint32_t)iter);
                ca_win_flush(wins[i].wid, 0, 0, wins[i].w, wins[i].h);
            }
            appearance_toggles++;
            app_idx++;
        }

        /* 6. Cmd+Tab HUD open/close cycles */
        if (!hud_active && !minimized_active && hud_idx < 3 && done_frames >= hud_milestones[hud_idx]) {
            ca_wm_action(0, CA_WM_ACT_SWITCHER_OPEN, 0, 0, 0, 0, NULL);
            hud_active = 1;
            hud_until_frame = done_frames + 10;
            hud_idx++;
        } else if (hud_active && done_frames >= hud_until_frame) {
            ca_wm_action(0, CA_WM_ACT_SWITCHER_CANCEL, 0, 0, 0, 0, NULL);
            hud_active = 0;
            hud_cycles++;
        }

        /* 7. Rapid client connect/create/destroy + abrupt SIGKILL teardown */
        if (!minimized_active && !hud_active && churn_idx < 4 && done_frames >= churn_milestones[churn_idx]) {
            int do_kill = churn_sigkill[churn_idx];
            run_churn_child(argv[0], do_kill);
            if (do_kill) sigkills++;
            else clean_churns++;
            churn_idx++;
        }

        /* Trigger a real dirty-rect content flush on Window 0 every iteration */
        render_window_surface(wins[0].surf, wins[0].kind, dark, (uint32_t)iter);
        ca_win_flush(wins[0].wid, 0, 0, wins[0].w, wins[0].h);

        wait_for_next_frame(prev_frames, &st);
        if (st.frames_total > prev_frames) {
            if (nsamples < max_samples)
                samples_us[nsamples++] = st.last_frame_us;
            prev_frames = st.frames_total;
        }

        done_frames = (prev_frames >= start_frames) ? (prev_frames - start_frames) : 0;

        /* Frame ~50 baseline snapshot */
        if (!snap50_done && done_frames >= 50) {
            snap50_done = 1;
            int ws_ports = -1;
            uint64_t ws_rss_kb = 0;
            query_ws_proc_metrics(ws_pid, &ws_ports, &ws_rss_kb);
            printf("SOAK_SNAP_50 frames=%llu delta=%llu active_windows=%u active_surfaces=%u "
                   "ws_ports=%d ws_rss_kb=%llu dead_cleanups=%u max_dirty=%u\n",
                   (unsigned long long)st.frames_total,
                   (unsigned long long)done_frames,
                   st.active_windows,
                   st.active_surfaces,
                   ws_ports,
                   (unsigned long long)ws_rss_kb,
                   st.dead_cleanups,
                   st.max_dirty_rects);
            fflush(stdout);
        }

        /* Mid-soak visual checkpoint (~frame 260): crisp multi-window frosted overlap */
        if (!mid_done && done_frames >= 260 && !minimized_active && !hud_active) {
            mid_done = 1;
            wins[0].x = 76;  wins[0].y = 88;
            wins[1].x = 270; wins[1].y = 148;
            wins[2].x = 540; wins[2].y = 220;
            wins[3].x = 700; wins[3].y = 112;
            for (int i = 0; i < 4; i++) {
                CGPoint p = CGPointMake(wins[i].x, wins[i].y);
                SLSMoveWindow(cid, wins[i].wid, &p);
                SLSOrderWindow(cid, wins[i].wid, kCGSOrderAbove, 0);
                render_window_surface(wins[i].surf, wins[i].kind, dark, (uint32_t)iter);
                ca_win_flush(wins[i].wid, 0, 0, wins[i].w, wins[i].h);
            }
            ca_wm_action(wins[3].wid, CA_WM_ACT_FOCUS, 0, 0, 0, 0, NULL);
            usleep(120000);
            printf("SOAK_MID_READY delta=%llu dark=%d w0=%u:%d,%d,%d,%d w1=%u:%d,%d,%d,%d\n",
                   (unsigned long long)done_frames, dark,
                   wins[0].wid, wins[0].x, wins[0].y, wins[0].w, wins[0].h,
                   wins[1].wid, wins[1].x, wins[1].y, wins[1].w, wins[1].h);
            fflush(stdout);
            if (mid_gate != NULL) {
                for (int w = 0; w < 300; w++) {
                    struct stat sb;
                    if (stat(mid_gate, &sb) == 0)
                        break;
                    usleep(100000);
                }
            }
            /* Refresh prev_frames after any QMP interactive drag/resize */
            if (ca_query_stats(&st) == 0)
                prev_frames = st.frames_total;
        }
    }

    /* Compute p50 / p95 / p99 from recorded soak samples */
    double p50_ms = 0.0, p95_ms = 0.0, p99_ms = 0.0;
    if (nsamples > 0) {
        qsort(samples_us, nsamples, sizeof(uint64_t), cmp_u64);
        size_t i50 = (nsamples * 50u) / 100u; if (i50 >= nsamples) i50 = nsamples - 1;
        size_t i95 = (nsamples * 95u) / 100u; if (i95 >= nsamples) i95 = nsamples - 1;
        size_t i99 = (nsamples * 99u) / 100u; if (i99 >= nsamples) i99 = nsamples - 1;
        p50_ms = (double)samples_us[i50] / 1000.0;
        p95_ms = (double)samples_us[i95] / 1000.0;
        p99_ms = (double)samples_us[i99] / 1000.0;
    }
    free(samples_us);

    (void)ca_query_stats(&st);
    int ws_ports_500 = -1;
    uint64_t ws_rss_500 = 0;
    query_ws_proc_metrics(ws_pid, &ws_ports_500, &ws_rss_500);
    uint64_t total_delta = (st.frames_total >= start_frames) ? (st.frames_total - start_frames) : 0;

    printf("SOAK_SNAP_500 frames=%llu delta=%llu samples=%zu active_windows=%u active_surfaces=%u "
           "ws_ports=%d ws_rss_kb=%llu dead_cleanups=%u last_teardown_us=%llu "
           "p50_ms=%.2f p95_ms=%.2f p99_ms=%.2f server_p99_ms=%.2f max_dirty=%u full_flushes=%llu "
           "resizes=%d sigkills=%d clean_churns=%d appearance_toggles=%d min_cycles=%d hud_cycles=%d\n",
           (unsigned long long)st.frames_total,
           (unsigned long long)total_delta,
           nsamples,
           st.active_windows,
           st.active_surfaces,
           ws_ports_500,
           (unsigned long long)ws_rss_500,
           st.dead_cleanups,
           (unsigned long long)st.last_teardown_us,
           p50_ms, p95_ms, p99_ms,
           (double)st.p99_us / 1000.0,
           st.max_dirty_rects,
           (unsigned long long)st.full_flushes,
           resizes, sigkills, clean_churns, appearance_toggles, min_cycles, hud_cycles);
    fflush(stdout);

    /* Clean teardown: release all 4 windows and restore Light appearance */
    for (int i = 0; i < 4; i++) {
        if (wins[i].wid != 0)
            SLSReleaseWindow(cid, wins[i].wid);
        if (wins[i].surf != NULL) {
            CFRelease(wins[i].surf);
            wins[i].surf = NULL;
        }
    }
    ca_wm_action(0, CA_WM_ACT_SET_APPEARANCE, 0, 0, 0, 0, NULL);
    usleep(250000);

    ca_msg_comp_stats_rep_t st_post;
    memset(&st_post, 0, sizeof(st_post));
    (void)ca_query_stats(&st_post);
    int ws_ports_post = -1;
    uint64_t ws_rss_post = 0;
    query_ws_proc_metrics(ws_pid, &ws_ports_post, &ws_rss_post);
    printf("SOAK_POST_CLEAN frames=%llu active_windows=%u active_surfaces=%u "
           "ws_ports=%d ws_rss_kb=%llu dead_cleanups=%u dark_mode=%u\n",
           (unsigned long long)st_post.frames_total,
           st_post.active_windows,
           st_post.active_surfaces,
           ws_ports_post,
           (unsigned long long)ws_rss_post,
           st_post.dead_cleanups,
           st_post.dark_mode);
    fflush(stdout);
    return 0;
}
