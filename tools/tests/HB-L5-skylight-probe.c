/* SPDX-License-Identifier: MPL-2.0
 * HB-L5-skylight-probe.c -- Cold-boot gate probe for HB-L5-skylight-damage-modeset:
 *   1. Dynamic display geometry + 2x HiDPI backingScaleFactor negotiation
 *   2. 3s idle window with 0 frames presented (including idle tick)
 *   3. Two concurrent client processes rendering overlapping alpha surfaces
 *      with QMP click-to-raise z-order + active-app menu bar switch
 *   4. SIGKILL client 1 -> clean window removal, client 2 pixel restoration,
 *      active-app switch back to client 2, and 0 leaked surfaces/ports
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <math.h>
#include <time.h>
#include <sys/wait.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurfaceRef.h>
#include <SkyLight/SkyLight.h>
#include "../../CoreServices/SkyLightServer/CARenderProto.h"

static int g_fail = 0;

static void chk(const char *name, int cond)
{
    printf("HB-L5 %s %s\n", cond ? "OK" : "FAIL", name);
    fflush(stdout);
    if (!cond)
        g_fail++;
}

static mach_port_t lookup_carender(void)
{
    mach_port_t p = MACH_PORT_NULL;
    for (int i = 0; i < 60; i++) {
        if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &p) == KERN_SUCCESS &&
            p != MACH_PORT_NULL)
            return p;
        usleep(100000);
    }
    return MACH_PORT_NULL;
}

static kern_return_t ca_rpc_simple(mach_port_t server, void *req, size_t req_sz,
                                   mach_msg_id_t id, int is_complex,
                                   void *rep, size_t rep_sz)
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
    kr = mach_msg(h, MACH_SEND_MSG | MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                  (mach_msg_size_t)req_sz, (mach_msg_size_t)rep_sz,
                  reply, 5000, MACH_PORT_NULL);
    mach_port_mod_refs(mach_task_self(), reply, MACH_PORT_RIGHT_RECEIVE, -1);
    if (kr == KERN_SUCCESS && rep != NULL)
        memcpy(rep, req, 0); /* silence unused */
    return kr;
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
                      reply, 5000, MACH_PORT_NULL);
    }
    mach_port_mod_refs(mach_task_self(), reply, MACH_PORT_RIGHT_RECEIVE, -1);
    (void)ca_rpc_simple;
    return kr;
}

static int get_disp_props(mach_port_t server, ca_msg_disp_props_rep_t *out)
{
    ca_msg_disp_props_req_t req;
    memset(&req, 0, sizeof(req));
    req.action = CA_DISP_PROP_GET;
    struct {
        ca_msg_disp_props_rep_t rep;
        mach_msg_trailer_t trailer;
    } rbuf;
    if (ca_rpc_buf(server, &req, sizeof(req), CA_MSG_DISPLAY_PROPERTIES, 0,
                   &rbuf, sizeof(rbuf)) != KERN_SUCCESS || rbuf.rep.status != 0)
        return -1;
    *out = rbuf.rep;
    return 0;
}

static int set_disp_scale(mach_port_t server, float scale, ca_msg_disp_props_rep_t *out)
{
    ca_msg_disp_props_req_t req;
    memset(&req, 0, sizeof(req));
    req.action = CA_DISP_PROP_SET_SCALE;
    req.requested_scale = scale;
    struct {
        ca_msg_disp_props_rep_t rep;
        mach_msg_trailer_t trailer;
    } rbuf;
    if (ca_rpc_buf(server, &req, sizeof(req), CA_MSG_DISPLAY_PROPERTIES, 0,
                   &rbuf, sizeof(rbuf)) != KERN_SUCCESS || rbuf.rep.status != 0)
        return -1;
    if (out)
        *out = rbuf.rep;
    return 0;
}

static int get_win_state(mach_port_t server, uint32_t wid, ca_msg_win_state_rep_t *out)
{
    ca_msg_win_get_state_req_t req;
    memset(&req, 0, sizeof(req));
    req.wid = wid;
    struct {
        ca_msg_win_state_rep_t rep;
        mach_msg_trailer_t trailer;
    } rbuf;
    if (ca_rpc_buf(server, &req, sizeof(req), CA_MSG_WIN_GET_STATE, 0,
                   &rbuf, sizeof(rbuf)) != KERN_SUCCESS || rbuf.rep.status != 0)
        return -1;
    *out = rbuf.rep;
    return 0;
}

static void send_idle_tick(mach_port_t server)
{
    ca_msg_desktop_ctrl_req_t req;
    memset(&req, 0, sizeof(req));
    req.action = CA_DESKTOP_ACT_TICK;
    struct {
        ca_msg_desktop_ctrl_rep_t rep;
        mach_msg_trailer_t trailer;
    } rbuf;
    (void)ca_rpc_buf(server, &req, sizeof(req), CA_MSG_DESKTOP_CONTROL, 0,
                     &rbuf, sizeof(rbuf));
}

static IOSurfaceRef create_solid_surface(int w, int h, uint32_t bgra)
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
    if (!surf) return NULL;
    if (IOSurfaceLock(surf, 0, NULL) == KERN_SUCCESS) {
        uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(surf);
        size_t stride = IOSurfaceGetBytesPerRow(surf);
        for (int y = 0; y < h; y++) {
            uint32_t *row = (uint32_t *)(base + (size_t)y * stride);
            for (int x = 0; x < w; x++)
                row[x] = bgra;
        }
        IOSurfaceUnlock(surf, 0, NULL);
    }
    return surf;
}

static int run_client(int which)
{
    CGSConnectionID cid = 0;
    if (SLSNewConnection(0, &cid) != 0 || cid == 0) {
        fprintf(stderr, "HB-L5 client%d SLSNewConnection failed\n", which);
        return 2;
    }
    mach_port_t server = lookup_carender();
    if (server == MACH_PORT_NULL)
        return 3;

    int x = (which == 1) ? 100 : 200;
    int y = (which == 1) ? 120 : 160;
    int w = 260, h = 200;
    /* Client 1: vibrant RED opaque; Client 2: vibrant GREEN alpha=0.80 */
    uint32_t bgra = (which == 1) ? 0xFFE62828u : 0xFF20D040u;
    float alpha = (which == 1) ? 1.0f : 0.80f;
    const char *title = (which == 1) ? "AlphaApp" : "BetaApp";
    const char *wid_path = (which == 1) ? "/tmp/hb_l5_c1.wid" : "/tmp/hb_l5_c2.wid";

    CGRect rect = CGRectMake(0, 0, w, h);
    CGSRegionRef rgn = NULL;
    SLSNewRegionWithRect(&rect, &rgn);
    CGSWindowID wid = 0;
    int err = SLSNewWindow(cid, 2, (float)x, (float)y, rgn, &wid);
    if (rgn) SLSReleaseRegion(rgn);
    if (err != 0 || wid == 0) {
        fprintf(stderr, "HB-L5 client%d SLSNewWindow failed err=%d\n", which, err);
        return 4;
    }

    IOSurfaceRef surf = create_solid_surface(w, h, bgra);
    if (!surf) return 5;
    mach_port_t sp = IOSurfaceCreateMachPort(surf);
    if (sp == MACH_PORT_NULL) return 6;

    /* Attach IOSurface */
    ca_msg_win_set_surface_req_t sreq;
    memset(&sreq, 0, sizeof(sreq));
    sreq.body.msgh_descriptor_count = 1;
    sreq.surface_port.name = sp;
    sreq.surface_port.disposition = MACH_MSG_TYPE_COPY_SEND;
    sreq.surface_port.type = MACH_MSG_PORT_DESCRIPTOR;
    sreq.wid = wid;
    struct { ca_msg_win_rep_t rep; mach_msg_trailer_t tr; } wrep;
    ca_rpc_buf(server, &sreq, sizeof(sreq), CA_MSG_WIN_SET_SURFACE, 1, &wrep, sizeof(wrep));
    mach_port_deallocate(mach_task_self(), sp);

    /* Set alpha */
    ca_msg_win_set_attrs_req_t areq;
    memset(&areq, 0, sizeof(areq));
    areq.wid = wid;
    areq.mask = CA_WIN_ATTR_ALPHA | CA_WIN_ATTR_OPAQUE;
    areq.alpha = alpha;
    areq.opaque = (which == 1) ? 1u : 0u;
    ca_rpc_buf(server, &areq, sizeof(areq), CA_MSG_WIN_SET_ATTRS, 0, &wrep, sizeof(wrep));

    /* Set title */
    ca_msg_win_set_title_req_t treq;
    memset(&treq, 0, sizeof(treq));
    treq.wid = wid;
    treq.titled = 1;
    strncpy(treq.title, title, CA_TITLE_MAX - 1);
    ca_rpc_buf(server, &treq, sizeof(treq), CA_MSG_WIN_SET_TITLE, 0, &wrep, sizeof(wrep));

    /* Order front */
    SLSOrderWindow(cid, wid, 1, 0);

    FILE *fp = fopen(wid_path, "w");
    if (fp) {
        fprintf(fp, "%u\n", wid);
        fclose(fp);
    }

    /* Sleep quietly until killed by coordinator */
    for (;;)
        sleep(60);
    return 0;
}

static uint32_t wait_wid_file(const char *path)
{
    for (int i = 0; i < 100; i++) {
        FILE *fp = fopen(path, "r");
        if (fp) {
            unsigned int wid = 0;
            int n = fscanf(fp, "%u", &wid);
            fclose(fp);
            if (n == 1 && wid != 0)
                return (uint32_t)wid;
        }
        usleep(100000);
    }
    return 0;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc >= 3 && strcmp(argv[1], "--client") == 0)
        return run_client(atoi(argv[2]));

    mach_port_t server = lookup_carender();
    chk("carender_lookup", server != MACH_PORT_NULL);
    if (server == MACH_PORT_NULL)
        return 1;

    /* 1. Dynamic resolution & 2x HiDPI backingScaleFactor negotiation */
    ca_msg_disp_props_rep_t dp0, dp2, dp1;
    memset(&dp0, 0, sizeof(dp0));
    memset(&dp2, 0, sizeof(dp2));
    memset(&dp1, 0, sizeof(dp1));
    int got_px = (get_disp_props(server, &dp0) == 0);
    uint32_t pw = dp0.pixel_width, ph = dp0.pixel_height;
    float s0 = dp0.backing_scale;
    printf("HB-L5 display pixel=%ux%u scale=%.1f logical=%ux%u fb=%u\n",
           pw, ph, s0, dp0.logical_width, dp0.logical_height, dp0.fb_available);
    chk("display_live_pixel_size", got_px && pw > 0 && ph > 0);
    chk("display_scale_initial", fabsf(s0 - 1.0f) < 0.01f || fabsf(s0 - 2.0f) < 0.01f);

    int set2 = (set_disp_scale(server, 2.0f, &dp2) == 0);
    chk("hidpi_negotiate_2x", set2 && fabsf(dp2.backing_scale - 2.0f) < 0.01f &&
        dp2.logical_width == pw / 2 && dp2.logical_height == ph / 2);

    int set_bad = (set_disp_scale(server, 3.5f, NULL) == 0);
    chk("hidpi_reject_invalid_scale", !set_bad);

    int set1 = (set_disp_scale(server, 1.0f, &dp1) == 0);
    chk("hidpi_restore_1x", set1 && fabsf(dp1.backing_scale - 1.0f) < 0.01f &&
        dp1.logical_width == pw && dp1.logical_height == ph);

    /* Wait 300ms for scale-restore present to settle before 3s idle test */
    usleep(300000);

    /* 2. 3s idle window: 0 redundant frames presented */
    ca_msg_disp_props_rep_t idle0, idle1;
    memset(&idle0, 0, sizeof(idle0));
    memset(&idle1, 0, sizeof(idle1));
    get_disp_props(server, &idle0);
    uint32_t seq0 = idle0.present_seq;
    usleep(1000000);
    send_idle_tick(server); /* verify even loginwindow tick presents 0 frames */
    usleep(2200000);
    get_disp_props(server, &idle1);
    uint32_t seq1 = idle1.present_seq;
    printf("HB-L5-IDLE-CHECK seq0=%u seq1=%u delta=%u\n", seq0, seq1, seq1 - seq0);
    chk("idle_3s_zero_presents", seq1 == seq0);
    if (seq1 == seq0)
        printf("HB-L5-IDLE-PASS seq0=%u seq1=%u delta=0\n", seq0, seq1);

    /* Record baseline resource counts before spawning clients */
    ca_msg_disp_props_rep_t base_props;
    memset(&base_props, 0, sizeof(base_props));
    chk("base_props", get_disp_props(server, &base_props) == 0);
    printf("HB-L5 baseline wins=%u surfs=%u conns=%u ctx=%u\n",
           base_props.active_windows, base_props.active_surfaces,
           base_props.active_connections, base_props.active_contexts);

    unlink("/tmp/hb_l5_c1.wid");
    unlink("/tmp/hb_l5_c2.wid");

    /* 3. Spawn two concurrent client processes */
    pid_t c1 = fork();
    if (c1 == 0) {
        execl(argv[0], argv[0], "--client", "1", NULL);
        _exit(99);
    }
    uint32_t wid1 = wait_wid_file("/tmp/hb_l5_c1.wid");
    chk("client1_started", c1 > 0 && wid1 != 0);

    pid_t c2 = fork();
    if (c2 == 0) {
        execl(argv[0], argv[0], "--client", "2", NULL);
        _exit(99);
    }
    uint32_t wid2 = wait_wid_file("/tmp/hb_l5_c2.wid");
    chk("client2_started", c2 > 0 && wid2 != 0);

    usleep(300000);
    ca_msg_win_state_rep_t st2;
    memset(&st2, 0, sizeof(st2));
    chk("stage1_state", get_win_state(server, wid2, &st2) == 0);
    chk("stage1_beta_focused", st2.focused_wid == wid2 && strcmp(st2.active_title, "BetaApp") == 0);

    printf("HB-L5-STAGE-1-READY c1_wid=%u c2_wid=%u\n", wid1, wid2);
    fflush(stdout);

    /* Wait for QMP click-to-raise on client 1 exposed area (140, 160) */
    int raised = 0;
    ca_msg_win_state_rep_t st1;
    memset(&st1, 0, sizeof(st1));
    for (int i = 0; i < 150; i++) {
        if (get_win_state(server, wid1, &st1) == 0 &&
            st1.focused_wid == wid1 &&
            strcmp(st1.active_title, "AlphaApp") == 0) {
            raised = 1;
            break;
        }
        usleep(100000);
    }
    chk("stage2_click_raise_and_menubar", raised);
    printf("HB-L5-STAGE-2-RAISED focused_wid=%u active_title=%s\n",
           st1.focused_wid, st1.active_title);
    fflush(stdout);

    /* Give QMP script time to capture stage2.png */
    usleep(2500000);

    /* 4. SIGKILL client 1 -> verify clean teardown & client 2 restored */
    kill(c1, SIGKILL);
    int wstatus = 0;
    waitpid(c1, &wstatus, 0);

    int c1_cleaned = 0;
    ca_msg_disp_props_rep_t p_after_c1;
    ca_msg_win_state_rep_t st_after_c1;
    memset(&p_after_c1, 0, sizeof(p_after_c1));
    memset(&st_after_c1, 0, sizeof(st_after_c1));
    for (int i = 0; i < 60; i++) {
        if (get_disp_props(server, &p_after_c1) == 0 &&
            get_win_state(server, wid2, &st_after_c1) == 0 &&
            p_after_c1.active_windows == base_props.active_windows + 1 &&
            p_after_c1.active_surfaces == base_props.active_surfaces + 1 &&
            p_after_c1.active_connections == base_props.active_connections + 1 &&
            st_after_c1.focused_wid == wid2 &&
            strcmp(st_after_c1.active_title, "BetaApp") == 0) {
            c1_cleaned = 1;
            break;
        }
        usleep(100000);
    }
    chk("sigkill_c1_clean_teardown", c1_cleaned);
    printf("HB-L5-STAGE-3-KILLED rem_wins=%u rem_surfs=%u rem_conns=%u focused=%u active=%s\n",
           p_after_c1.active_windows, p_after_c1.active_surfaces,
           p_after_c1.active_connections, st_after_c1.focused_wid,
           st_after_c1.active_title);
    fflush(stdout);

    /* Give QMP script time to capture stage3.png */
    usleep(2500000);

    /* SIGKILL client 2 as well -> verify 0 leaked windows/surfaces/connections */
    kill(c2, SIGKILL);
    waitpid(c2, &wstatus, 0);

    int c2_cleaned = 0;
    ca_msg_disp_props_rep_t p_final;
    memset(&p_final, 0, sizeof(p_final));
    for (int i = 0; i < 60; i++) {
        if (get_disp_props(server, &p_final) == 0 &&
            p_final.active_windows == base_props.active_windows &&
            p_final.active_surfaces == base_props.active_surfaces &&
            p_final.active_connections == base_props.active_connections) {
            c2_cleaned = 1;
            break;
        }
        usleep(100000);
    }
    chk("sigkill_c2_zero_leaks", c2_cleaned);
    printf("HB-L5 final wins=%u surfs=%u conns=%u (baseline=%u/%u/%u)\n",
           p_final.active_windows, p_final.active_surfaces,
           p_final.active_connections, base_props.active_windows,
           base_props.active_surfaces, base_props.active_connections);

    if (g_fail == 0) {
        printf("HB-L5-SKYLIGHT-PASS\n");
        return 0;
    }
    printf("HB-L5-SKYLIGHT-FAIL failures=%d\n", g_fail);
    return 1;
}
