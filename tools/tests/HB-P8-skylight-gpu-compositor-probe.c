/* SPDX-License-Identifier: MPL-2.0 */
/* HB-P8-skylight-gpu-compositor-probe.c -- Dual-arch verification probe for
 * P8-GPU-4 (SkyLightServer Vulkan 1.3 GPU Compositor, Decoupled Hardware
 * Cursor & CVDisplayLink Fence Pacing).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <math.h>
#include <stdatomic.h>
#include <sys/mman.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <servers/bootstrap.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreVideo/CVDisplayLink.h>
#include <IOSurface/IOSurfaceRef.h>
#include <SkyLight/SkyLight.h>
#include "../../CoreServices/SkyLightServer/CARenderProto.h"
#include "../../CoreServices/SkyLightServer/CARenderServerCore.h"
#include "../../include/eden/EdenDisplayVBlank.h"

static int g_fail = 0;

static void chk(const char *name, int cond)
{
    printf("P8-GPU4 %s %s\n", cond ? "OK" : "FAIL", name);
    fflush(stdout);
    if (!cond)
        g_fail++;
}

static mach_port_t lookup_carender(void)
{
    mach_port_t p = MACH_PORT_NULL;
    for (int i = 0; i < 80; i++) {
        if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &p) == KERN_SUCCESS &&
            p != MACH_PORT_NULL)
            return p;
        usleep(100000);
    }
    return MACH_PORT_NULL;
}

static kern_return_t ca_rpc_buf(mach_port_t server, void *req, size_t req_sz,
                                mach_msg_id_t id, int is_complex,
                                void *rep_buf, size_t rep_buf_sz)
{
    mach_port_t reply = MACH_PORT_NULL;
    kern_return_t kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply);
    if (kr != KERN_SUCCESS)
        return kr;
    mach_msg_header_t *h = (mach_msg_header_t *)req;
    h->msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_COPY_SEND,
                                      MACH_MSG_TYPE_MAKE_SEND_ONCE, 0,
                                      is_complex ? MACH_MSGH_BITS_COMPLEX : 0);
    h->msgh_size = (mach_msg_size_t)req_sz;
    h->msgh_remote_port = server;
    h->msgh_local_port = reply;
    h->msgh_id = id;
    kr = mach_msg(h, MACH_SEND_MSG, (mach_msg_size_t)req_sz, 0,
                  MACH_PORT_NULL, 5000, MACH_PORT_NULL);
    if (kr == KERN_SUCCESS) {
        memset(rep_buf, 0, rep_buf_sz);
        kr = mach_msg((mach_msg_header_t *)rep_buf,
                      MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                      0, (mach_msg_size_t)rep_buf_sz,
                      reply, 25000, MACH_PORT_NULL);
    }
    mach_port_mod_refs(mach_task_self(), reply, MACH_PORT_RIGHT_RECEIVE, -1);
    return kr;
}

static int get_comp_stats(mach_port_t server, ca_msg_comp_stats_rep_t *out)
{
    ca_msg_comp_stats_req_t req;
    memset(&req, 0, sizeof(req));
    struct {
        ca_msg_comp_stats_rep_t rep;
        mach_msg_trailer_t trailer;
    } rbuf;
    if (ca_rpc_buf(server, &req, sizeof(req), CA_MSG_COMP_STATS, 0,
                   &rbuf, sizeof(rbuf)) != KERN_SUCCESS || rbuf.rep.status != 0)
        return -1;
    *out = rbuf.rep;
    return 0;
}

static int set_appearance(mach_port_t server, int dark)
{
    ca_msg_wm_action_req_t req;
    memset(&req, 0, sizeof(req));
    req.action = CA_WM_ACT_SET_APPEARANCE;
    req.x = dark ? 1 : 0;
    req.w = dark ? 1 : 0;
    struct {
        ca_msg_win_rep_t rep;
        mach_msg_trailer_t trailer;
    } rbuf;
    if (ca_rpc_buf(server, &req, sizeof(req), CA_MSG_WIN_WM_ACTION, 0,
                   &rbuf, sizeof(rbuf)) != KERN_SUCCESS)
        return -1;
    return 0;
}

static int set_window_surface(mach_port_t server, uint32_t wid, IOSurfaceRef surf)
{
    mach_port_t sp = IOSurfaceCreateMachPort(surf);
    if (sp == MACH_PORT_NULL) return -1;
    ca_msg_win_set_surface_req_t sreq;
    memset(&sreq, 0, sizeof(sreq));
    sreq.body.msgh_descriptor_count = 1;
    sreq.surface_port.name = sp;
    sreq.surface_port.disposition = MACH_MSG_TYPE_COPY_SEND;
    sreq.surface_port.type = MACH_MSG_PORT_DESCRIPTOR;
    sreq.wid = wid;
    struct { ca_msg_win_rep_t rep; mach_msg_trailer_t tr; } wrep;
    kern_return_t kr = ca_rpc_buf(server, &sreq, sizeof(sreq),
                                  CA_MSG_WIN_SET_SURFACE, 1, &wrep, sizeof(wrep));
    mach_port_deallocate(mach_task_self(), sp);
    return (kr == KERN_SUCCESS && wrep.rep.status == 0) ? 0 : -1;
}

static int flush_window(mach_port_t server, uint32_t wid, int w, int h)
{
    ca_msg_win_flush_req_t req;
    memset(&req, 0, sizeof(req));
    req.wid = wid;
    req.dirty_x = 0;
    req.dirty_y = 0;
    req.dirty_w = w;
    req.dirty_h = h;
    struct { ca_msg_win_rep_t rep; mach_msg_trailer_t tr; } wrep;
    kern_return_t kr = ca_rpc_buf(server, &req, sizeof(req),
                                  CA_MSG_WIN_FLUSH, 0, &wrep, sizeof(wrep));
    return (kr == KERN_SUCCESS && wrep.rep.status == 0) ? 0 : -1;
}

static void set_window_attrs(mach_port_t server, uint32_t wid, float alpha, int opaque)
{
    ca_msg_win_set_attrs_req_t areq;
    memset(&areq, 0, sizeof(areq));
    areq.wid = wid;
    areq.mask = CA_WIN_ATTR_ALPHA | CA_WIN_ATTR_OPAQUE;
    areq.alpha = alpha;
    areq.opaque = opaque ? 1u : 0u;
    struct { ca_msg_win_rep_t rep; mach_msg_trailer_t tr; } wrep;
    ca_rpc_buf(server, &areq, sizeof(areq), CA_MSG_WIN_SET_ATTRS, 0, &wrep, sizeof(wrep));
}

static void set_window_backdrop(mach_port_t server, uint32_t wid,
                                int32_t material, int32_t appearance,
                                float blur_radius, float corner_radius, float tint_opacity)
{
    ca_msg_win_set_backdrop_req_t breq;
    memset(&breq, 0, sizeof(breq));
    breq.wid = wid;
    breq.material = material;
    breq.appearance = appearance;
    breq.blur_radius = blur_radius;
    breq.corner_radius = corner_radius;
    breq.tint_opacity = tint_opacity;
    struct { ca_msg_win_rep_t rep; mach_msg_trailer_t tr; } wrep;
    ca_rpc_buf(server, &breq, sizeof(breq), CA_MSG_WIN_SET_BACKDROP, 0, &wrep, sizeof(wrep));
}

static void set_window_title(mach_port_t server, uint32_t wid, const char *title)
{
    ca_msg_win_set_title_req_t treq;
    memset(&treq, 0, sizeof(treq));
    treq.wid = wid;
    treq.titled = 1;
    strncpy(treq.title, title, sizeof(treq.title) - 1);
    struct { ca_msg_win_rep_t rep; mach_msg_trailer_t tr; } wrep;
    ca_rpc_buf(server, &treq, sizeof(treq), CA_MSG_WIN_SET_TITLE, 0, &wrep, sizeof(wrep));
}

static IOSurfaceRef create_surface(int w, int h)
{
    int32_t iw = w, ih = h, bpe = 4, bpr = w * 4, pfmt = 0x42475241;
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 5,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!dict) return NULL;
    CFNumberRef nw = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &iw);
    CFNumberRef nh = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &ih);
    CFNumberRef nbpe = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpe);
    CFNumberRef nbpr = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpr);
    CFNumberRef npfmt = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &pfmt);
    CFDictionarySetValue(dict, kIOSurfaceWidth, nw);
    CFDictionarySetValue(dict, kIOSurfaceHeight, nh);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerElement, nbpe);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerRow, nbpr);
    CFDictionarySetValue(dict, kIOSurfacePixelFormat, npfmt);
    IOSurfaceRef surf = IOSurfaceCreate(dict);
    CFRelease(nw); CFRelease(nh); CFRelease(nbpe); CFRelease(nbpr); CFRelease(npfmt);
    CFRelease(dict);
    return surf;
}

static void paint_showcase_surface(IOSurfaceRef surf, int w, int h, int style, int frame, int dark)
{
    if (!surf) return;
    if (IOSurfaceLock(surf, 0, NULL) != KERN_SUCCESS) return;
    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(surf);
    size_t stride = IOSurfaceGetBytesPerRow(surf);
    for (int y = 0; y < h; y++) {
        uint32_t *row = (uint32_t *)(base + (size_t)y * stride);
        for (int x = 0; x < w; x++) {
            uint8_t r, g, b, a = 255;
            if (style == 0) {
                /* Translucent Harmony sidebar + clean content cards */
                int is_sidebar = (x < w / 3);
                if (is_sidebar) {
                    if (dark) {
                        r = 34; g = 36; b = 42; a = 140;
                        if (y >= 24 && y < 52 && x >= 12 && x < w / 3 - 12) {
                            r = 64; g = 142; b = 255; a = 225;
                        } else if (y >= 64 && y < 86 && x >= 12 && x < w / 3 - 16) {
                            r = 58; g = 62; b = 70; a = 185;
                        }
                    } else {
                        r = 244; g = 242; b = 238; a = 145;
                        if (y >= 24 && y < 52 && x >= 12 && x < w / 3 - 12) {
                            r = 48; g = 120; b = 245; a = 225;
                        } else if (y >= 64 && y < 86 && x >= 12 && x < w / 3 - 16) {
                            r = 215; g = 213; b = 208; a = 185;
                        }
                    }
                } else {
                    if (dark) {
                        r = 30; g = 32; b = 36; a = 242;
                        if (x >= w / 3 + 18 && x < w - 18 && y >= 20 && y < 92) {
                            r = 40; g = 46; b = 58; a = 248;
                        } else if (x >= w / 3 + 18 && x < w - 18 && y >= 106 && y < h - 20) {
                            r = 38; g = 40; b = 46; a = 248;
                        }
                    } else {
                        r = 250; g = 249; b = 247; a = 240;
                        if (x >= w / 3 + 18 && x < w - 18 && y >= 20 && y < 92) {
                            r = 238; g = 243; b = 252; a = 248;
                        } else if (x >= w / 3 + 18 && x < w - 18 && y >= 106 && y < h - 20) {
                            r = 244; g = 243; b = 240; a = 248;
                        }
                    }
                }
            } else if (style == 1) {
                /* Vibrant animated media / GPU showcase window */
                int shift = (frame * 5) % 256;
                r = (uint8_t)(38 + ((x * 160) / (w ? w : 1)));
                g = (uint8_t)(82 + ((y * 130) / (h ? h : 1)));
                b = (uint8_t)(165 + (((x + y + shift) / 4) % 75));
                /* Animated smooth bar */
                int bar_x = (frame * 9) % (w - 40);
                if (y >= h - 38 && y < h - 18 && x >= 20 && x < 20 + bar_x) {
                    r = 255; g = 255; b = 255;
                }
                a = 255;
            } else {
                /* Floating translucent HUD inspector */
                if (dark) {
                    r = 28; g = 30; b = 36; a = 130;
                    if (x >= 16 && x < w - 16 && y >= 18 && y < 44) {
                        r = 72; g = 148; b = 255; a = 235;
                    } else if (x >= 16 && x < w - 16 && y >= 56 && y < 82) {
                        r = 56; g = 60; b = 70; a = 195;
                    }
                } else {
                    r = 242; g = 244; b = 248; a = 128;
                    if (x >= 16 && x < w - 16 && y >= 18 && y < 44) {
                        r = 48; g = 124; b = 245; a = 235;
                    } else if (x >= 16 && x < w - 16 && y >= 56 && y < 82) {
                        r = 210; g = 214; b = 222; a = 195;
                    }
                }
            }
            /* Premultiplied BGRA */
            uint32_t pr = ((uint32_t)r * a + 127u) / 255u;
            uint32_t pg = ((uint32_t)g * a + 127u) / 255u;
            uint32_t pb = ((uint32_t)b * a + 127u) / 255u;
            row[x] = ((uint32_t)a << 24) | (pr << 16) | (pg << 8) | pb;
        }
    }
    IOSurfaceUnlock(surf, 0, NULL);
}

/* --- CVDisplayLink callback --- */
typedef struct {
    _Atomic int count;
    _Atomic int non_monotonic;
    _Atomic uint64_t prev_host;
    _Atomic uint64_t first_host;
    _Atomic uint64_t last_host;
    _Atomic int bad_scale;
} dl_ctx_t;

static CVReturn dl_cb(CVDisplayLinkRef link,
                      const CVTimeStamp *inNow,
                      const CVTimeStamp *inOutputTime,
                      CVOptionFlags flagsIn,
                      CVOptionFlags *flagsOut,
                      void *ctx_ptr)
{
    (void)link; (void)inOutputTime; (void)flagsIn; (void)flagsOut;
    dl_ctx_t *c = (dl_ctx_t *)ctx_ptr;
    uint64_t h = inNow->hostTime;
    uint64_t prev = atomic_exchange(&c->prev_host, h);
    if (prev != 0 && h <= prev)
        atomic_fetch_add(&c->non_monotonic, 1);
    if (prev == 0)
        atomic_store(&c->first_host, h);
    atomic_store(&c->last_host, h);
    if (inNow->videoTimeScale != 600 || inNow->videoRefreshPeriod != 10)
        atomic_fetch_add(&c->bad_scale, 1);
    atomic_fetch_add(&c->count, 1);
    return kCVReturnSuccess;
}

static void test_cvdisplaylink(void)
{
    /* Verify VBlank shared page created by SkyLightServer */
    typedef struct {
        uint64_t magic;
        _Atomic uint64_t seq;
        _Atomic uint64_t host_time;
        _Atomic uint64_t refresh_ns;
    } vb_page_t;

    int vbfd = open(EDEN_DISPLAY_VBLANK_PATH, O_RDONLY);
    int vb_ok = 0;
    uint64_t vb_seq = 0;
    if (vbfd >= 0) {
        void *m = mmap(NULL, 4096, PROT_READ, MAP_SHARED, vbfd, 0);
        close(vbfd);
        if (m != MAP_FAILED) {
            const vb_page_t *vb = (const vb_page_t *)m;
            if (vb->magic == EDEN_DISPLAY_VBLANK_MAGIC) {
                vb_ok = 1;
                vb_seq = atomic_load(&vb->seq);
            }
            munmap(m, 4096);
        }
    }
    printf("P8-GPU4 INFO vblank_page_ok=%d vblank_seq=%llu\n",
           vb_ok, (unsigned long long)vb_seq);
    chk("vblank_shared_page_present", vb_ok == 1);

    CVDisplayLinkRef dl = NULL;
    dl_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    CVReturn cr = CVDisplayLinkCreateWithActiveCGDisplays(&dl);
    chk("cvdisplaylink_create", cr == kCVReturnSuccess && dl != NULL);
    if (!dl) return;
    CVDisplayLinkSetOutputCallback(dl, dl_cb, &ctx);
    cr = CVDisplayLinkStart(dl);
    chk("cvdisplaylink_start", cr == kCVReturnSuccess && CVDisplayLinkIsRunning(dl));
    usleep(500000);
    CVDisplayLinkStop(dl);
    double actual_period = CVDisplayLinkGetActualOutputVideoRefreshPeriod(dl);
    CVDisplayLinkRelease(dl);

    int cnt = atomic_load(&ctx.count);
    int non_mono = atomic_load(&ctx.non_monotonic);
    int bad_scale = atomic_load(&ctx.bad_scale);
    printf("P8-GPU4 INFO cvdisplaylink callbacks=%d non_monotonic=%d period=%.5fs\n",
           cnt, non_mono, actual_period);
    chk("cvdisplaylink_callbacks_steady", cnt >= 8);
    chk("cvdisplaylink_strictly_monotonic", non_mono == 0 && bad_scale == 0);
}

static int cmp_u64(const void *a, const void *b)
{
    uint64_t ua = *(const uint64_t *)a;
    uint64_t ub = *(const uint64_t *)b;
    return (ua < ub) ? -1 : (ua > ub ? 1 : 0);
}

int main(int argc, char **argv)
{
    const char *phase = "default";
    int wait_qmp = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--phase") == 0 && i + 1 < argc)
            phase = argv[++i];
        else if (strcmp(argv[i], "--wait-qmp") == 0)
            wait_qmp = 1;
    }

    printf("P8-GPU4 START phase=%s wait_qmp=%d\n", phase, wait_qmp);
    fflush(stdout);

    mach_port_t server = lookup_carender();
    chk("lookup_carender", server != MACH_PORT_NULL);
    if (server == MACH_PORT_NULL)
        return 1;

    CGSConnectionID cid = 0;
    chk("sls_new_connection", SLSNewConnection(0, &cid) == 0 && cid != 0);
    if (cid == 0)
        return 1;

    ca_msg_comp_stats_rep_t st0;
    memset(&st0, 0, sizeof(st0));
    chk("comp_stats_baseline", get_comp_stats(server, &st0) == 0);
    printf("P8-GPU4 BASELINE frames=%llu wins=%u surfs=%u scale=%.1f\n",
           (unsigned long long)st0.frames_total,
           st0.active_windows, st0.active_surfaces, st0.backing_scale);

    /* 1. Multi-window overlapping Harmony composition + 30-frame animation */
    CGSWindowID w1 = 0, w2 = 0, w3 = 0;
    CGRect r1 = CGRectMake(0, 0, 420, 290);
    CGRect r2 = CGRectMake(0, 0, 360, 240);
    CGRect r3 = CGRectMake(0, 0, 220, 140);
    CGSRegionRef rg1 = NULL, rg2 = NULL, rg3 = NULL;
    SLSNewRegionWithRect(&r1, &rg1);
    SLSNewRegionWithRect(&r2, &rg2);
    SLSNewRegionWithRect(&r3, &rg3);

    SLSNewWindow(cid, 2, 70.0f, 80.0f, rg1, &w1);
    SLSNewWindow(cid, 2, 260.0f, 150.0f, rg2, &w2);
    SLSNewWindow(cid, 2, 520.0f, 100.0f, rg3, &w3);
    if (rg1) SLSReleaseRegion(rg1);
    if (rg2) SLSReleaseRegion(rg2);
    if (rg3) SLSReleaseRegion(rg3);
    chk("create_showcase_windows", w1 != 0 && w2 != 0 && w3 != 0);

    IOSurfaceRef s1 = create_surface(420, 290);
    IOSurfaceRef s2 = create_surface(360, 240);
    IOSurfaceRef s3 = create_surface(220, 140);
    chk("create_showcase_surfaces", s1 != NULL && s2 != NULL && s3 != NULL);

    paint_showcase_surface(s1, 420, 290, 0, 0, 0);
    paint_showcase_surface(s2, 360, 240, 1, 0, 0);
    paint_showcase_surface(s3, 220, 140, 2, 0, 0);

    set_window_title(server, w1, "Harmony Workspace");
    set_window_title(server, w2, "Vulkan Compositor Demo");
    set_window_title(server, w3, "Inspector HUD");

    set_window_attrs(server, w1, 0.94f, 0);
    set_window_attrs(server, w2, 1.00f, 1);
    set_window_attrs(server, w3, 0.92f, 0);

    set_window_backdrop(server, w1, 1 /* sidebar */, 0 /* AUTO */, 24.0f, 12.0f, 0.42f);
    set_window_backdrop(server, w3, 2 /* hud */, 0 /* AUTO */, 24.0f, 14.0f, 0.36f);

    chk("attach_w1", set_window_surface(server, w1, s1) == 0);
    chk("attach_w2", set_window_surface(server, w2, s2) == 0);
    chk("attach_w3", set_window_surface(server, w3, s3) == 0);

    SLSOrderWindow(cid, w1, 1, 0);
    SLSOrderWindow(cid, w2, 1, 0);
    SLSOrderWindow(cid, w3, 1, 0);

    /* Animate w2 for 25 frames and measure present p99 */
    mach_timebase_info_data_t tb;
    mach_timebase_info(&tb);
    uint64_t lat_us[25];
    for (int f = 0; f < 25; f++) {
        paint_showcase_surface(s2, 360, 240, 1, f, 0);
        uint64_t t0 = mach_absolute_time();
        flush_window(server, w2, 360, 240);
        uint64_t dt = mach_absolute_time() - t0;
        lat_us[f] = (uint64_t)((double)dt * (double)tb.numer /
                               (double)(tb.denom ? tb.denom : 1) / 1000.0);
    }
    qsort(lat_us, 25, sizeof(uint64_t), cmp_u64);
    uint64_t p50 = lat_us[12];
    uint64_t p99 = lat_us[24];
    printf("P8-GPU4 PERF phase=%s p50_us=%llu p99_us=%llu\n",
           phase, (unsigned long long)p50, (unsigned long long)p99);
    fflush(stdout);

    /* Light-mode screenshot hook */
    set_appearance(server, 0);
    flush_window(server, w1, 420, 290);
    flush_window(server, w2, 360, 240);
    flush_window(server, w3, 220, 140);
    printf("P8-GPU4-SCENE-LIGHT-%s\n", phase);
    fflush(stdout);
    if (wait_qmp)
        usleep(1200000);

    /* Dark-mode screenshot hook */
    paint_showcase_surface(s1, 420, 290, 0, 0, 1);
    paint_showcase_surface(s3, 220, 140, 2, 0, 1);
    set_appearance(server, 1);
    flush_window(server, w1, 420, 290);
    flush_window(server, w2, 360, 240);
    flush_window(server, w3, 220, 140);
    printf("P8-GPU4-SCENE-DARK-%s\n", phase);
    fflush(stdout);
    if (wait_qmp)
        usleep(1200000);

    /* Restore Light mode */
    paint_showcase_surface(s1, 420, 290, 0, 0, 0);
    paint_showcase_surface(s3, 220, 140, 2, 0, 0);
    set_appearance(server, 0);
    flush_window(server, w1, 420, 290);
    flush_window(server, w2, 360, 240);
    flush_window(server, w3, 220, 140);

    /* 2. CVDisplayLink 60Hz monotonic pacing + VBlank shared page test */
    test_cvdisplaylink();

    /* 3. Pure pointer sweep test (hardware cursor decoupling) */
    if (wait_qmp && strcmp(phase, "default") == 0) {
        ca_msg_comp_stats_rep_t sw0, sw1;
        get_comp_stats(server, &sw0);
        printf("P8-GPU4-CURSOR-SWEEP-START frames=%llu\n",
               (unsigned long long)sw0.frames_total);
        fflush(stdout);
        usleep(1500000);
        get_comp_stats(server, &sw1);
        uint64_t delta_f = (sw1.frames_total >= sw0.frames_total)
                               ? (sw1.frames_total - sw0.frames_total)
                               : 0;
        printf("P8-GPU4-CURSOR-SWEEP-END frames=%llu delta_frames=%llu\n",
               (unsigned long long)sw1.frames_total,
               (unsigned long long)delta_f);
        fflush(stdout);
    }

    /* Clean up showcase windows */
    SLSReleaseWindow(cid, w1);
    SLSReleaseWindow(cid, w2);
    SLSReleaseWindow(cid, w3);
    CFRelease(s1);
    CFRelease(s2);
    CFRelease(s3);
    usleep(100000);

    /* 4. 110x IOSurface + Window create/destroy stress test (zero leaks) */
    ca_msg_comp_stats_rep_t st_pre, st_post;
    get_comp_stats(server, &st_pre);
    int stress_ok = 1;
    for (int i = 0; i < 110; i++) {
        CGRect rr = CGRectMake(0, 0, 96, 96);
        CGSRegionRef rgr = NULL;
        SLSNewRegionWithRect(&rr, &rgr);
        CGSWindowID tw = 0;
        if (SLSNewWindow(cid, 2, 40.0f + (float)(i % 10) * 8.0f, 60.0f, rgr, &tw) != 0 || tw == 0) {
            if (rgr) SLSReleaseRegion(rgr);
            stress_ok = 0;
            break;
        }
        if (rgr) SLSReleaseRegion(rgr);
        IOSurfaceRef ts = create_surface(96, 96);
        if (!ts) {
            SLSReleaseWindow(cid, tw);
            stress_ok = 0;
            break;
        }
        if (set_window_surface(server, tw, ts) != 0) {
            CFRelease(ts);
            SLSReleaseWindow(cid, tw);
            stress_ok = 0;
            break;
        }
        SLSOrderWindow(cid, tw, 1, 0);
        if ((i % 20) == 0)
            flush_window(server, tw, 96, 96);
        SLSReleaseWindow(cid, tw);
        CFRelease(ts);
    }
    usleep(100000);
    get_comp_stats(server, &st_post);
    printf("P8-GPU4 STRESS iterations=110 pre_wins=%u post_wins=%u pre_surfs=%u post_surfs=%u\n",
           st_pre.active_windows, st_post.active_windows,
           st_pre.active_surfaces, st_post.active_surfaces);
    chk("stress_110_cycles_ok", stress_ok == 1);
    chk("stress_zero_leaked_windows", st_post.active_windows <= st_pre.active_windows);
    chk("stress_zero_leaked_surfaces", st_post.active_surfaces <= st_pre.active_surfaces);

    printf("P8-GPU4-%s phase=%s fails=%d\n",
           (g_fail == 0) ? "PASS" : "FAIL", phase, g_fail);
    fflush(stdout);
    return (g_fail == 0) ? 0 : 1;
}
