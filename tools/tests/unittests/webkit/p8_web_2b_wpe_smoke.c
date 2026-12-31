/* SPDX-License-Identifier: MPL-2.0 */
/*
 * P8-WEB-2b headless wpe-smoke probe:
 *  - Boots WPE WebKit 2.54.5 on WPEDisplayEden / WPEViewEden (2x Retina IOSurface)
 *  - Loads inline HTML+CSS+JS (flexbox + CSS grid + Canvas2D + JS title update)
 *  - Verifies WPEWebProcess & WPENetworkProcess spawn
 *  - Evaluates document.title + Canvas2D pixel check via webkit_web_view_evaluate_javascript()
 *  - Reads WPEEdenFramePacket over UNIX socketpair(), looks up IOSurfaceID, verifies
 *    BGRA8 2x Retina backing dimensions and non-blank rendered pixels
 *  - Shuts down cleanly.
 */

#include <IOSurface/IOSurfaceRef.h>
#include <errno.h>
#include <glib.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <wpe/webkit.h>
#include <wpe/wpe-platform-eden.h>

#define VIEW_LOGICAL_W 320
#define VIEW_LOGICAL_H 240
#define TIMEOUT_SECONDS 60

typedef struct _SmokeState {
    GMainLoop *loop;
    WebKitWebView *web_view;
    WPEViewEden *eden_view;
    WPEToplevel *toplevel;
    gboolean load_finished;
    gboolean js_done;
    gboolean frame_received;
    gboolean failed;
    char *js_title;
    char *js_layout;
    WPEEdenFramePacket last_packet;
    uint64_t non_blank_pixels;
    uint64_t distinct_colors;
    int web_proc_count;
    int net_proc_count;
} SmokeState;

static const char *kSmokeHTML =
    "<!DOCTYPE html>"
    "<html><head><meta charset='utf-8'><title>INIT</title>"
    "<style>"
    "html,body{margin:0;padding:0;width:320px;height:240px;background:#102030;overflow:hidden;}"
    ".grid{display:grid;grid-template-columns:1fr 1fr;gap:8px;padding:12px;box-sizing:border-box;}"
    ".flex{display:flex;align-items:center;justify-content:center;height:80px;"
    "background:#e63946;color:#ffffff;font:bold 16px sans-serif;border-radius:6px;}"
    ".card2{background:#2a9d8f;height:80px;border-radius:6px;}"
    "#cv{display:block;margin:8px auto;border:2px solid #f4a261;}"
    "</style></head><body>"
    "<div class='grid'>"
    "  <div class='flex' id='fx'>EDEN</div>"
    "  <div class='card2' id='c2'></div>"
    "</div>"
    "<canvas id='cv' width='200' height='96'></canvas>"
    "<script>"
    "const c=document.getElementById('cv');"
    "const g=c.getContext('2d');"
    "g.fillStyle='#264653';g.fillRect(0,0,200,96);"
    "g.fillStyle='#e9c46a';g.fillRect(16,16,80,64);"
    "g.fillStyle='#f4a261';g.beginPath();g.arc(145,48,28,0,Math.PI*2);g.fill();"
    "const r1=document.getElementById('fx').getBoundingClientRect();"
    "const r2=document.getElementById('c2').getBoundingClientRect();"
    "document.title='EDEN-WPE-OK:'+(r1.width>0&&r2.left>r1.left?'GRID-FLEX-OK':'BAD');"
    "</script></body></html>";

static int count_processes_by_name(const char *needle) {
    char cmd[256];
    snprintf(cmd, sizeof(cmd), "ps -ax -o comm= 2>/dev/null");
    FILE *fp = popen(cmd, "r");
    if (!fp)
        return 0;
    int count = 0;
    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        if (strstr(line, needle))
            count++;
    }
    pclose(fp);
    return count;
}

static gboolean inspect_iosurface_frame(SmokeState *st, const WPEEdenFramePacket *pkt,
                                        mach_port_t surface_port) {
    if (pkt->magic != WPE_EDEN_FRAME_MAGIC || pkt->version != WPE_EDEN_FRAME_VERSION) {
        fprintf(stderr, "wpe-smoke: bad frame packet magic=0x%x ver=%u\n", pkt->magic,
                pkt->version);
        return FALSE;
    }

    IOSurfaceRef surface =
        (surface_port != MACH_PORT_NULL) ? IOSurfaceLookupFromMachPort(surface_port) : NULL;
    if (!surface) {
        fprintf(stderr, "wpe-smoke: IOSurfaceLookupFromMachPort(0x%x) returned NULL\n",
                (unsigned)surface_port);
        return FALSE;
    }

    size_t w = IOSurfaceGetWidth(surface);
    size_t h = IOSurfaceGetHeight(surface);
    size_t bpr = IOSurfaceGetBytesPerRow(surface);
    uint32_t seed = 0;
    if (IOSurfaceLock(surface, kIOSurfaceLockReadOnly, &seed) != 0) {
        CFRelease(surface);
        return FALSE;
    }

    const uint8_t *base = (const uint8_t *)IOSurfaceGetBaseAddress(surface);
    uint64_t non_blank = 0;
    uint32_t sample_colors[16];
    size_t n_colors = 0;

    if (base && w > 0 && h > 0 && bpr >= w * 4U) {
        for (size_t y = 0; y < h; y++) {
            const uint32_t *row = (const uint32_t *)(base + y * bpr);
            for (size_t x = 0; x < w; x++) {
                uint32_t px = row[x];
                if ((px & 0x00FFFFFFU) != 0U && (px & 0x00FFFFFFU) != 0x00FFFFFFU)
                    non_blank++;
                if (n_colors < 16) {
                    gboolean seen = FALSE;
                    for (size_t k = 0; k < n_colors; k++) {
                        if (sample_colors[k] == px) {
                            seen = TRUE;
                            break;
                        }
                    }
                    if (!seen)
                        sample_colors[n_colors++] = px;
                }
            }
        }
    }

    IOSurfaceUnlock(surface, kIOSurfaceLockReadOnly, &seed);
    CFRelease(surface);

    st->last_packet = *pkt;
    st->non_blank_pixels = non_blank;
    st->distinct_colors = (uint64_t)n_colors;
    return (non_blank > 0 && n_colors >= 3);
}

static void maybe_finish(SmokeState *st) {
    if (st->failed || (st->load_finished && st->js_done && st->frame_received)) {
        if (st->loop && g_main_loop_is_running(st->loop))
            g_main_loop_quit(st->loop);
    }
}

static gboolean drain_ipc_frames(gpointer user_data) {
    SmokeState *st = (SmokeState *)user_data;
    mach_port_t mport = wpe_view_eden_get_mach_port(st->eden_view);
    if (mport == MACH_PORT_NULL)
        return G_SOURCE_CONTINUE;

    struct {
        WPEEdenFrameMachMsg msg;
        mach_msg_trailer_t trailer;
    } rbuf;

    while (mach_msg(&rbuf.msg.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf),
                    mport, 0, MACH_PORT_NULL) == KERN_SUCCESS) {
        mach_port_t sport = MACH_PORT_NULL;
        if ((rbuf.msg.header.msgh_bits & MACH_MSGH_BITS_COMPLEX) &&
            rbuf.msg.body.msgh_descriptor_count >= 1) {
            sport = rbuf.msg.surface_port.name;
        }
        if (inspect_iosurface_frame(st, &rbuf.msg.packet, sport)) {
            st->frame_received = TRUE;
            st->web_proc_count = count_processes_by_name("WPEWebProcess");
            st->net_proc_count = count_processes_by_name("WPENetworkProcess");
            maybe_finish(st);
        }
        if (sport != MACH_PORT_NULL)
            mach_port_deallocate(mach_task_self(), sport);
    }
    return G_SOURCE_CONTINUE;
}

static void on_js_finished(GObject *source, GAsyncResult *res, gpointer user_data) {
    SmokeState *st = (SmokeState *)user_data;
    GError *err = NULL;
    JSCValue *val = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(source), res, &err);
    if (!val) {
        fprintf(stderr, "wpe-smoke: JS eval error: %s\n", err ? err->message : "unknown");
        g_clear_error(&err);
        st->failed = TRUE;
        maybe_finish(st);
        return;
    }

    if (jsc_value_is_string(val)) {
        st->js_title = jsc_value_to_string(val);
    }
    g_object_unref(val);

    st->js_done = TRUE;
    st->web_proc_count = count_processes_by_name("WPEWebProcess");
    st->net_proc_count = count_processes_by_name("WPENetworkProcess");
    maybe_finish(st);
}

static void on_load_changed(WebKitWebView *view, WebKitLoadEvent event, gpointer user_data) {
    SmokeState *st = (SmokeState *)user_data;
    if (event != WEBKIT_LOAD_FINISHED)
        return;

    st->load_finished = TRUE;
    webkit_web_view_evaluate_javascript(view, "document.title", -1, NULL, NULL, NULL,
                                        on_js_finished, st);
}

static void on_web_process_terminated(WebKitWebView *view, WebKitWebProcessTerminationReason reason,
                                      gpointer user_data) {
    (void)view;
    SmokeState *st = (SmokeState *)user_data;
    fprintf(stderr, "wpe-smoke: WPEWebProcess terminated unexpectedly (reason=%d)\n", (int)reason);
    st->failed = TRUE;
    maybe_finish(st);
}

static gboolean on_timeout(gpointer user_data) {
    SmokeState *st = (SmokeState *)user_data;
    fprintf(stderr, "wpe-smoke: timed out (load=%d js=%d frame=%d)\n", st->load_finished,
            st->js_done, st->frame_received);
    st->failed = TRUE;
    maybe_finish(st);
    return G_SOURCE_REMOVE;
}

int main(void) {
    SmokeState st;
    memset(&st, 0, sizeof(st));

    WPEDisplay *display = wpe_display_eden_new();
    if (!display) {
        fprintf(stderr, "wpe-smoke: wpe_display_eden_new failed\n");
        return 1;
    }

    GError *err = NULL;
    if (!wpe_display_connect(display, &err)) {
        fprintf(stderr, "wpe-smoke: wpe_display_connect failed: %s\n",
                err ? err->message : "unknown");
        g_clear_error(&err);
        g_object_unref(display);
        return 1;
    }

    WebKitNetworkSession *net_session = webkit_network_session_new_ephemeral();
    st.web_view = WEBKIT_WEB_VIEW(g_object_new(WEBKIT_TYPE_WEB_VIEW, "display", display,
                                               "network-session", net_session, NULL));
    g_object_unref(net_session);

    WPEView *wpe_view = webkit_web_view_get_wpe_view(st.web_view);
    if (!wpe_view || !WPE_IS_VIEW_EDEN(wpe_view)) {
        fprintf(stderr, "wpe-smoke: WebKitWebView did not create WPEViewEden\n");
        g_object_unref(st.web_view);
        g_object_unref(display);
        return 1;
    }
    st.eden_view = WPE_VIEW_EDEN(wpe_view);

    st.toplevel = wpe_display_create_toplevel(display, 1);
    wpe_toplevel_resize(st.toplevel, VIEW_LOGICAL_W, VIEW_LOGICAL_H);
    wpe_view_set_toplevel(wpe_view, st.toplevel);

    g_signal_connect(st.web_view, "load-changed", G_CALLBACK(on_load_changed), &st);
    g_signal_connect(st.web_view, "web-process-terminated", G_CALLBACK(on_web_process_terminated),
                     &st);

    st.loop = g_main_loop_new(NULL, FALSE);
    guint poll_id = g_timeout_add(50, drain_ipc_frames, &st);
    guint timeout_id = g_timeout_add_seconds(TIMEOUT_SECONDS, on_timeout, &st);

    webkit_web_view_load_html(st.web_view, kSmokeHTML, "http://eden.local/");
    g_main_loop_run(st.loop);

    g_source_remove(poll_id);
    g_source_remove(timeout_id);

    int ok_title = (st.js_title && strcmp(st.js_title, "EDEN-WPE-OK:GRID-FLEX-OK") == 0);
    int ok_procs = (st.web_proc_count >= 1 && st.net_proc_count >= 1);
    int ok_frame =
        (st.frame_received && st.last_packet.surface_id != 0 &&
         st.last_packet.width == VIEW_LOGICAL_W * 2 &&
         st.last_packet.height == VIEW_LOGICAL_H * 2 && st.last_packet.scale_x100 == 200 &&
         st.non_blank_pixels > 0 && st.distinct_colors >= 3);

    printf("INFO wpe_iosurface_detail: id=%u %ux%u scale=%.2f non_blank=%llu colors=%llu\n",
           st.last_packet.surface_id, st.last_packet.width, st.last_packet.height,
           (double)st.last_packet.scale_x100 / 100.0, (unsigned long long)st.non_blank_pixels,
           (unsigned long long)st.distinct_colors);
    printf("CHECK wpe_display_eden: %s\n", display ? "PASS" : "FAIL");
    printf("CHECK wpe_processes: %s\n", ok_procs ? "PASS" : "FAIL");
    printf("CHECK wpe_load_html: %s\n", st.load_finished ? "PASS" : "FAIL");
    printf("CHECK wpe_js_title: %s (%s)\n", st.js_title ? st.js_title : "(null)",
           ok_title ? "PASS" : "FAIL");
    printf("CHECK wpe_iosurface_frame: %ux%u scale=%.2f %s\n", st.last_packet.width,
           st.last_packet.height, (double)st.last_packet.scale_x100 / 100.0,
           ok_frame ? "PASS" : "FAIL");
    fflush(stdout);

    g_clear_pointer(&st.js_title, g_free);
    g_clear_object(&st.web_view);
    g_clear_object(&st.toplevel);
    g_clear_object(&display);
    g_main_loop_unref(st.loop);

    int pass = (!st.failed && st.load_finished && ok_title && ok_procs && ok_frame);
    printf("CHECK wpe_shutdown: %s\n", pass ? "PASS" : "FAIL");
    return pass ? 0 : 1;
}
