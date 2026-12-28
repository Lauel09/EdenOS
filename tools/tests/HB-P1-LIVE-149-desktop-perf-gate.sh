#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# HB-P1-LIVE-149-desktop-perf-gate.sh -- GitHub #149 desktop responsiveness
# gate: theme/blur switching, live resize without stretched contents, real
# Atlas zoom meeting the Dock, and Dock hover frame budgets at 2x Retina.
#
# Usage:
#   sh tools/tests/HB-P1-LIVE-149-desktop-perf-gate.sh --host-only
#   sh tools/tests/HB-P1-LIVE-149-desktop-perf-gate.sh --arch arm64 [--smp 4] [--max-load N]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

HOST_ONLY=0
ARCH_ARG="arm64"
SMP="${EDEN_PERF_SMP:-4}"
MAX_LOAD=""

while [ "$#" -gt 0 ]; do
    case "$1" in
        --host-only|--self-test)
            HOST_ONLY=1
            shift
            ;;
        --arch)
            [ "$#" -ge 2 ] || gate_die "--arch requires arm64"
            ARCH_ARG="$2"
            shift 2
            ;;
        --arch=*)
            ARCH_ARG="${1#--arch=}"
            shift
            ;;
        --smp)
            [ "$#" -ge 2 ] || gate_die "--smp requires a positive integer"
            SMP="$2"
            shift 2
            ;;
        --max-load)
            [ "$#" -ge 2 ] || gate_die "--max-load requires a number"
            MAX_LOAD="$2"
            shift 2
            ;;
        -h|--help)
            echo "Usage: $0 [--host-only] [--arch arm64] [--smp 4] [--max-load N]"
            exit 0
            ;;
        *)
            gate_die "Unknown argument: $1"
            ;;
    esac
done

if [ "$HOST_ONLY" = 1 ]; then
    gate_init "P1-LIVE-149-desktop-perf" --arch "$ARCH_ARG" --host-only
else
    [ "$ARCH_ARG" = "arm64" ] || gate_die "Live P1-LIVE-149 gate runs on --arch arm64 only (use --host-only for host unit suite)"
    gate_init "P1-LIVE-149-desktop-perf" --arch "$ARCH_ARG"
fi

HOST_TEST_SRC="$GATE_ROOT/tools/tests/unittests/desktop/p1_live149_desktop_perf_test.c"
[ -f "$HOST_TEST_SRC" ] || gate_die "Missing host unit test: $HOST_TEST_SRC"
PROBE="$GATE_ROOT/tools/tests/desktop-e2e/cpu_perf_probe.py"

gate_info "[host] Compiling and running GitHub #149 unit test"
HOST_BIN="$GATE_OUT/p1_live149_host_test"
/usr/bin/clang -O2 -I"$GATE_ROOT/include" -I"$GATE_ROOT/CoreServices/SkyLightServer" \
    "$HOST_TEST_SRC" -std=c11 -lm -framework IOSurface -framework CoreFoundation \
    -o "$HOST_BIN"
"$HOST_BIN" | tee "$GATE_OUT/host-unit.out"

python3 "$PROBE" --desktop-self-test \
    --json-out "$GATE_OUT/desktop-selftest.json" | tail -n 12

if [ "$HOST_ONLY" = 1 ]; then
    echo "PASS: HB-P1-LIVE-149-desktop-perf-gate --host-only"
    exit 0
fi

python3 -m py_compile "$PROBE" "$GATE_ROOT/tools/tests/desktop-e2e/gui_probes.py"

find_edk2() {
    _qbin="$1"
    _fname="$2"
    _qdir=$(dirname -- "$_qbin")
    for _cand in \
        "$_qdir/../share/qemu/$_fname" \
        "/usr/local/share/qemu/$_fname" \
        "/usr/share/qemu/$_fname" \
        "/usr/share/edk2/aarch64/$_fname" \
        "/usr/share/edk2/ovmf/$_fname"; do
        if [ -r "$_cand" ]; then
            echo "$_cand"
            return 0
        fi
    done
    return 1
}

BOOTSLOT=""
acquire_bootslot() {
    while true; do
        for _s in "$GATE_COORD/bootslot.1" "$GATE_COORD/bootslot.2"; do
            if mkdir "$_s" 2>/dev/null; then
                BOOTSLOT="$_s"
                printf '%s %s %s\n' "$GATE_ID" "$$" "$(date)" > "$BOOTSLOT/owner"
                return 0
            fi
            _o=$(awk '{print $2; exit}' "$_s/owner" 2>/dev/null || true)
            if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
                rm -rf "$_s"
            fi
        done
        sleep 2
    done
}
release_bootslot() {
    if [ -n "$BOOTSLOT" ]; then
        rm -rf "$BOOTSLOT"
        BOOTSLOT=""
    fi
}

_out="$GATE_OUT/arm64"
mkdir -p "$_out/shots"
gate_arch_vars "arm64"
_sys_src="$EDEN_SYSROOT"
_qbin=$(command -v qemu-system-aarch64 2>/dev/null || true)
[ -n "$_qbin" ] || gate_die "qemu-system-aarch64 not found in PATH"
_edk2=$(find_edk2 "$_qbin" "edk2-aarch64-code.fd") || gate_die "edk2-aarch64-code.fd not found"

T=$(mktemp -d /tmp/eden-p1-live-149.XXXXXX)
cleanup_gate() {
    if [ -f "$_out/qemu.pid" ]; then
        _qp=$(cat "$_out/qemu.pid" 2>/dev/null || true)
        [ -z "$_qp" ] || kill "$_qp" 2>/dev/null || true
        rm -f "$_out/qemu.pid"
    fi
    release_bootslot
    rm -rf "$T"
}
trap cleanup_gate INT TERM EXIT

gate_info "[arm64] Verifying SkyLightServer + AppKit binary hygiene"
if [ -f "$_sys_src/System/Library/CoreServices/SkyLightServer" ]; then
    gate_verify_bin "arm64" "$_sys_src/System/Library/CoreServices/SkyLightServer"
fi
gate_verify_bin "arm64" "$_sys_src/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"

# Private clone so the 2x display-mode staging never mutates the shared sysroot.
gate_info "[arm64] Cloning sysroot and staging 2x 2560x1600 display helper"
if ! cp -c -R "$_sys_src" "$T/sysroot" 2>/dev/null; then
    cp -R "$_sys_src" "$T/sysroot"
fi
_sys="$T/sysroot"
mkdir -p "$_sys/usr/local/bin" "$_sys/etc"
printf '2560x1600@2x\n' > "$_sys/etc/eden-display-mode"
_ws_plist="$_sys/System/Library/LaunchDaemons/com.apple.WindowServer.plist"
if [ -f "$_ws_plist" ]; then
    /usr/bin/python3 - "$_ws_plist" <<'PY'
import plistlib, sys
p = sys.argv[1]
with open(p, "rb") as f:
    d = plistlib.load(f)
d.setdefault("EnvironmentVariables", {})["EDEN_HIDPI"] = "2"
with open(p, "wb") as f:
    plistlib.dump(d, f)
PY
fi

HOST_SDK=$(xcrun --sdk macosx --show-sdk-path)
_wq_src="$T/p1_live_149_query.m"
_wq_bin="$T/p1_live_149_query"
cat > "$_wq_src" << 'CEOF'
#import <Foundation/Foundation.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <CoreGraphics/CoreGraphics.h>
#include <IOSurface/IOSurface.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>

#define CA_RENDER_SERVICE_NAME "com.apple.CARenderServer"
#define CA_MSG_WIN_GET_STATE 50115
#define CA_MSG_WIN_SET_ATTRS 50111
#define CA_MSG_WIN_LIST 50121
#define CA_WIN_ATTR_MENUBAR_EXTRA (1u << 4)
#define CA_TITLE_MAX 64
#define CA_WIN_LIST_MAX 24
#define CA_APP_NAME_MAX 56

typedef uint32_t (*sls_main_conn_fn)(void);
typedef int (*sls_query_wm_fn)(uint32_t cid, uint32_t *outFocusedWid, uint32_t *outWinCount,
                               uint32_t *outVisCount, uint32_t *outSwitcher, char *outActiveApp,
                               size_t appLen, char *outActiveMenu, size_t menuLen);
typedef struct { mach_msg_header_t header; uint32_t wid; } win_state_req_t;
typedef struct {
    mach_msg_header_t header;
    int32_t status;
    uint32_t wid;
    int32_t x, y, w, h;
    uint32_t onscreen, titled, focused, closed_by_wm;
    uint64_t z_order;
    int32_t cursor_x, cursor_y;
    uint32_t cursor_btn, focused_wid, event_seq;
    char active_title[CA_TITLE_MAX];
    uint32_t hover_button, pressed_button;
    uint8_t extra_pad[64];
    mach_msg_trailer_t trailer;
} win_state_rep_t;

typedef struct {
    mach_msg_header_t header;
    uint32_t flags;
    int32_t query_x;
    int32_t query_y;
} win_list_req_t;
typedef struct {
    uint32_t wid;
    int32_t x, y, w, h;
    int32_t level;
    uint32_t onscreen, minimized, focused, titled;
    char title[CA_TITLE_MAX];
    int32_t owner_pid;
    char app_name[CA_APP_NAME_MAX];
} win_info_t;
typedef struct {
    mach_msg_header_t header;
    int32_t status;
    uint32_t count;
    uint32_t focused_wid;
    win_info_t wins[CA_WIN_LIST_MAX];
} win_list_rep_t;

static mach_port_t render_service(void) {
    mach_port_t srv = MACH_PORT_NULL;
    if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &srv) != KERN_SUCCESS)
        return MACH_PORT_NULL;
    return srv;
}

static int winlist_mode(int input, int32_t qx, int32_t qy) {
    mach_port_t srv = render_service();
    if (srv == MACH_PORT_NULL) return 6;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return 7;
    win_list_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = srv;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_LIST;
    req.flags = input ? 3u : 0u;
    req.query_x = qx;
    req.query_y = qy;
    kern_return_t kr = mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0,
                                MACH_PORT_NULL, 2000, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS) { mach_port_destroy(mach_task_self(), reply); return 8; }
    struct { win_list_rep_t rep; mach_msg_trailer_t trailer; } r;
    memset(&r, 0, sizeof(r));
    kr = mach_msg(&r.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(r), reply, 2000,
                  MACH_PORT_NULL);
    mach_port_destroy(mach_task_self(), reply);
    if (kr != KERN_SUCCESS) return 9;
    printf("WINLIST_COUNT %u focused=%u\n", r.rep.count, r.rep.focused_wid);
    for (uint32_t i = 0; i < r.rep.count && i < CA_WIN_LIST_MAX; i++) {
        const win_info_t *w = &r.rep.wins[i];
        printf("WINLIST idx=%u wid=%u level=%d focused=%u onscreen=%u rect=%d,%d,%d,%d|%s|%s\n",
               i, w->wid, w->level, w->focused, w->onscreen, w->x, w->y, w->w, w->h,
               w->title, w->app_name);
    }
    return 0;
}

static IOSurfaceRef make_probe_surface(int w, int h, int quad) {
    CFMutableDictionaryRef props = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!props) return NULL;
    int bpe = 4, bpr = w * 4, pf = (int)0x42475241;
    CFNumberRef nw = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &w);
    CFNumberRef nh = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &h);
    CFNumberRef nbpe = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpe);
    CFNumberRef nbpr = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpr);
    CFNumberRef npf = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &pf);
    CFDictionarySetValue(props, CFSTR("IOSurfaceWidth"), nw);
    CFDictionarySetValue(props, CFSTR("IOSurfaceHeight"), nh);
    CFDictionarySetValue(props, CFSTR("IOSurfaceBytesPerElement"), nbpe);
    CFDictionarySetValue(props, CFSTR("IOSurfaceBytesPerRow"), nbpr);
    CFDictionarySetValue(props, CFSTR("IOSurfacePixelFormat"), npf);
    IOSurfaceRef s = IOSurfaceCreate(props);
    CFRelease(nw); CFRelease(nh); CFRelease(nbpe); CFRelease(nbpr); CFRelease(npf);
    CFRelease(props);
    if (!s) return NULL;
    if (IOSurfaceLock(s, 0, NULL) == KERN_SUCCESS) {
        uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(s);
        size_t stride = IOSurfaceGetBytesPerRow(s);
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                uint8_t b = 0, g = 0, rr = 0, a = 255;
                if (quad) {
                    int right = (x >= w / 2), bottom = (y >= h / 2);
                    if (!right && !bottom) { rr = 255; g = 0; b = 0; }
                    else if (right && !bottom) { rr = 0; g = 255; b = 0; }
                    else if (!right && bottom) { rr = 0; g = 0; b = 255; }
                    else { rr = 255; g = 255; b = 0; }
                } else {
                    rr = 255; g = 128; b = 0;
                }
                uint8_t *px = base + (size_t)y * stride + (size_t)x * 4;
                px[0] = b; px[1] = g; px[2] = rr; px[3] = a;
            }
        }
        IOSurfaceUnlock(s, 0, NULL);
    }
    return s;
}

static uint32_t spawn_window(void *h, uint32_t cid, int32_t x, int32_t y, int32_t w, int32_t ht,
                             int level, const char *title, IOSurfaceRef surf) {
    typedef int (*new_region_fn)(const CGRect *, const void **);
    typedef int (*release_region_fn)(const void *);
    typedef int (*new_window_fn)(uint32_t, int, float, float, const void *, uint32_t *);
    typedef int (*set_level_fn)(uint32_t, uint32_t, int);
    typedef int (*set_surface_fn)(uint32_t, uint32_t, IOSurfaceRef);
    typedef int (*set_opacity_fn)(uint32_t, uint32_t, bool);
    typedef int (*set_title_meta_fn)(uint32_t, uint32_t, const void *);
    typedef int (*order_fn)(uint32_t, uint32_t, int, uint32_t);
    typedef int (*flush_fn)(uint32_t, uint32_t, const void *, CGRect);
    new_region_fn newRegion = (new_region_fn)dlsym(h, "SLSNewRegionWithRect");
    release_region_fn relRegion = (release_region_fn)dlsym(h, "SLSReleaseRegion");
    new_window_fn newWindow = (new_window_fn)dlsym(h, "SLSNewWindow");
    set_level_fn setLevel = (set_level_fn)dlsym(h, "SLSSetWindowLevel");
    set_surface_fn setSurface = (set_surface_fn)dlsym(h, "SLSSetWindowSurface");
    set_opacity_fn setOpacity = (set_opacity_fn)dlsym(h, "SLSSetWindowOpacity");
    set_title_meta_fn setTitle = (set_title_meta_fn)dlsym(h, "SLSSetWindowTitleMetadata");
    order_fn orderWin = (order_fn)dlsym(h, "SLSOrderWindow");
    flush_fn flushWin = (flush_fn)dlsym(h, "SLSFlushWindow");
    if (!newRegion || !relRegion || !newWindow || !setLevel || !setSurface || !setOpacity ||
        !setTitle || !orderWin || !flushWin) return 0;
    CGRect rect = CGRectMake(0.0, 0.0, (double)w, (double)ht);
    const void *rgn = NULL;
    if (newRegion(&rect, &rgn) != 0 || rgn == NULL) return 0;
    uint32_t wid = 0;
    int rc = newWindow(cid, 2, (float)x, (float)y, rgn, &wid);
    relRegion(rgn);
    if (rc != 0 || wid == 0) return 0;
    (void)setOpacity(cid, wid, true);
    (void)setSurface(cid, wid, surf);
    CFStringRef t = CFStringCreateWithCString(kCFAllocatorDefault, title, kCFStringEncodingUTF8);
    if (t) { (void)setTitle(cid, wid, t); CFRelease(t); }
    (void)setLevel(cid, wid, level);
    (void)orderWin(cid, wid, 1, 0);
    (void)flushWin(cid, wid, NULL, CGRectMake(0.0, 0.0, (double)w, (double)ht));
    return wid;
}

typedef struct {
    mach_msg_header_t header;
    uint32_t wid, mask;
    float alpha;
    int32_t level;
    uint32_t opaque, ignores_mouse_events;
} win_set_attrs_req_t;

static void set_menubar_extra(uint32_t wid, int me) {
    mach_port_t srv = render_service();
    if (srv == MACH_PORT_NULL) return;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return;
    win_set_attrs_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = srv;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_SET_ATTRS;
    req.wid = wid;
    req.mask = CA_WIN_ATTR_MENUBAR_EXTRA;
    req.opaque = me ? 1u : 0u;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                 2000, MACH_PORT_NULL) == KERN_SUCCESS) {
        uint64_t rbuf[16];
        (void)mach_msg((mach_msg_header_t *)rbuf, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf),
                       reply, 2000, MACH_PORT_NULL);
    }
    mach_port_destroy(mach_task_self(), reply);
}

static int64_t slow_now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + (int64_t)ts.tv_nsec;
}

typedef struct {
    uint32_t wid;
    const char *title;
    int scale_div; /* 2 = 1x surface on the 2x screen, 1 = 2x surface */
    int target_w, target_h;
    int last_w, last_h;
    int64_t due_ns;
} slow_probe_t;

static int spawn_mode(void) {
    void *h = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight", RTLD_LAZY);
    if (!h) return 1;
    sls_main_conn_fn mainConn = (sls_main_conn_fn)dlsym(h, "SLSMainConnectionID");
    if (!mainConn) return 2;
    uint32_t cid = mainConn();
    IOSurfaceRef alertSurf = make_probe_surface(200, 100, 0);
    IOSurfaceRef panelSurf = make_probe_surface(200, 100, 0);
    IOSurfaceRef scaleSurf = make_probe_surface(120, 80, 1);
    IOSurfaceRef slow1Surf = make_probe_surface(120, 80, 1);
    IOSurfaceRef slow2Surf = make_probe_surface(240, 160, 1);
    if (!alertSurf || !panelSurf || !scaleSurf || !slow1Surf || !slow2Surf) return 3;
    /* Alert-like modal (level 8) and floating panel (level 3) over normal apps. */
    uint32_t alert = spawn_window(h, cid, 40, 120, 200, 100, 8, "AlertProbe", alertSurf);
    uint32_t panel = spawn_window(h, cid, 40, 240, 200, 100, 3, "PanelProbe", panelSurf);
    /* 240x160 window with a 120x80 (1x) surface on the 2x screen: must scale. */
    uint32_t scale = spawn_window(h, cid, 40, 600, 240, 160, 0, "Scale1xProbe", scaleSurf);
    uint32_t slow1 = spawn_window(h, cid, 40, 800, 240, 160, 0, "Slow1xProbe", slow1Surf);
    uint32_t slow2 = spawn_window(h, cid, 40, 1000, 240, 160, 0, "Slow2xProbe", slow2Surf);
    printf("SPAWN_READY alert=%u panel=%u scale=%u slow1=%u slow2=%u\n", alert, panel, scale,
           slow1, slow2);
    fflush(stdout);
    typedef int (*get_bounds_fn)(uint32_t, uint32_t, void *);
    typedef int (*set_surface_fn)(uint32_t, uint32_t, IOSurfaceRef);
    typedef int (*flush_fn)(uint32_t, uint32_t, const void *, CGRect);
    get_bounds_fn getBounds = (get_bounds_fn)dlsym(h, "SLSGetWindowBounds");
    set_surface_fn setSurface = (set_surface_fn)dlsym(h, "SLSSetWindowSurface");
    flush_fn flushWin = (flush_fn)dlsym(h, "SLSFlushWindow");
    slow_probe_t probes[2] = {
        {slow1, "Slow1xProbe", 2, 240, 160, 240, 160, 0},
        {slow2, "Slow2xProbe", 1, 240, 160, 240, 160, 0},
    };
    for (;;) {
        int64_t now = slow_now_ns();
        for (int i = 0; i < 2; i++) {
            slow_probe_t *p = &probes[i];
            CGRect b;
            if (p->wid == 0 || !getBounds || !setSurface || !flushWin ||
                getBounds(cid, p->wid, &b) != 0)
                continue;
            int rw = (int)b.size.width, rh = (int)b.size.height;
            if (rw != p->target_w || rh != p->target_h) {
                p->target_w = rw;
                p->target_h = rh;
                p->due_ns = now + 1500000000LL;
            }
            if ((p->target_w != p->last_w || p->target_h != p->last_h) &&
                now >= p->due_ns) {
                int sw = p->scale_div == 2 ? p->target_w / 2 : p->target_w;
                int sh = p->scale_div == 2 ? p->target_h / 2 : p->target_h;
                IOSurfaceRef ns = make_probe_surface(sw > 0 ? sw : 1, sh > 0 ? sh : 1, 1);
                if (ns) {
                    (void)setSurface(cid, p->wid, ns);
                    (void)flushWin(cid, p->wid, NULL,
                                   CGRectMake(0.0, 0.0, (double)p->target_w,
                                              (double)p->target_h));
                    CFRelease(ns);
                    p->last_w = p->target_w;
                    p->last_h = p->target_h;
                    printf("SLOW_UPDATE %s %dx%d\n", p->title, p->last_w, p->last_h);
                    fflush(stdout);
                }
            }
        }
        usleep(20000);
    }
    return 0;
}

static int top_mode(void) {
    void *h = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight", RTLD_LAZY);
    if (!h) return 1;
    sls_main_conn_fn mainConn = (sls_main_conn_fn)dlsym(h, "SLSMainConnectionID");
    if (!mainConn) return 2;
    uint32_t cid = mainConn();
    IOSurfaceRef popupSurf = make_probe_surface(300, 120, 0);
    IOSurfaceRef saverSurf = make_probe_surface(1280, 800, 0);
    IOSurfaceRef barSurf = make_probe_surface(200, 52, 0);
    if (!popupSurf || !saverSurf || !barSurf) return 3;
    /* Create at y=0 with strip height so level 101 is set while y=0, then
     * grow to a popup-sized 300x120 frame still at y=0. */
    uint32_t popup = spawn_window(h, cid, 600, 0, 300, 52, 101, "Popup101Probe", popupSurf);
    typedef int (*new_region_fn)(const CGRect *, const void **);
    typedef int (*release_region_fn)(const void *);
    typedef int (*set_shape_fn)(uint32_t, uint32_t, float, float, const void *);
    new_region_fn newRegion = (new_region_fn)dlsym(h, "SLSNewRegionWithRect");
    release_region_fn relRegion = (release_region_fn)dlsym(h, "SLSReleaseRegion");
    set_shape_fn setShape = (set_shape_fn)dlsym(h, "SLSSetWindowShape");
    if (newRegion && relRegion && setShape && popup != 0) {
        CGRect pr = CGRectMake(0.0, 0.0, 300.0, 120.0);
        const void *rgn = NULL;
        if (newRegion(&pr, &rgn) == 0 && rgn != NULL) {
            (void)setShape(cid, popup, 600.0f, 0.0f, rgn);
            relRegion(rgn);
        }
    }
    uint32_t bar = spawn_window(h, cid, 2200, 0, 200, 52, 26, "MenuBarExtraProbe", barSurf);
    set_menubar_extra(bar, 1);
    uint32_t saver =
        spawn_window(h, cid, 0, 0, 2560, 1600, 1000, "ScreenSaver1000Probe", saverSurf);
    printf("TOP_READY popup=%u bar=%u saver=%u\n", popup, bar, saver);
    fflush(stdout);
    for (;;) sleep(60);
    return 0;
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--winlist") == 0) return winlist_mode(0, 0, 0);
    if (argc > 3 && strcmp(argv[1], "--hitlist") == 0)
        return winlist_mode(1, atoi(argv[2]), atoi(argv[3]));
    if (argc > 1 && strcmp(argv[1], "--spawn-test") == 0) return spawn_mode();
    if (argc > 1 && strcmp(argv[1], "--top-test") == 0) return top_mode();
    const char *needle = (argc > 1) ? argv[1] : "System Settings";
    void *h = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight", RTLD_LAZY);
    if (!h) return 1;
    sls_main_conn_fn mainConn = (sls_main_conn_fn)dlsym(h, "SLSMainConnectionID");
    sls_query_wm_fn queryWM = (sls_query_wm_fn)dlsym(h, "SLSQueryWMState");
    if (!mainConn || !queryWM) return 2;
    uint32_t cid = mainConn();
    uint32_t fwid = 0, wcnt = 0, vcnt = 0, sw = 0;
    char app[128], menu[128];
    memset(app, 0, sizeof(app)); memset(menu, 0, sizeof(menu));
    if (queryWM(cid, &fwid, &wcnt, &vcnt, &sw, app, sizeof(app), menu, sizeof(menu)) != 0)
        return 3;
    if (fwid == 0 || (needle[0] != '\0' && strstr(app, needle) == NULL)) {
        printf("WIN_NONE focused=%u app=%s\n", fwid, app);
        return 5;
    }
    mach_port_t srv = render_service();
    if (srv == MACH_PORT_NULL) return 6;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return 7;
    win_state_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = srv;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_GET_STATE;
    req.wid = fwid;
    kern_return_t kr = mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0,
                                MACH_PORT_NULL, 2000, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS) { mach_port_destroy(mach_task_self(), reply); return 8; }
    win_state_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    kr = mach_msg(&rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rep), reply, 2000,
                  MACH_PORT_NULL);
    mach_port_destroy(mach_task_self(), reply);
    if (kr != KERN_SUCCESS) return 9;
    printf("WIN_RECT wid=%u x=%d y=%d w=%d h=%d titled=%u app=%s\n",
           rep.wid, rep.x, rep.y, rep.w, rep.h, rep.titled, app);
    return 0;
}
CEOF
xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" -O2 \
    -Wno-deprecated-declarations -framework Foundation -framework IOSurface \
    "$_wq_src" -o "$_wq_bin"
gate_verify_bin "arm64" "$_wq_bin"
cp -f "$_wq_bin" "$_sys/usr/local/bin/p1_live_149_query"
chmod +x "$_sys/usr/local/bin/p1_live_149_query"

gate_info "[arm64] Building cold 2x disk image from private sysroot clone"
gate_acquire_lock
if sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real --low-disk-sidecars \
    --hfs-free-mb 64 --no-checksum --root "$_sys" --boot-args "serial=3" \
    -o "$T/gate.img" > "$_out/mkimage.log" 2>&1; then
    :
else
    tail -n 40 "$_out/mkimage.log" >&2 || true
    gate_release_lock
    gate_die "[arm64] mkimage.sh failed"
fi
gate_release_lock

acquire_bootslot
gate_info "[arm64] Booting 2x 2560x1600 HVF for #149 responsiveness + resize sampling"

python3 - "$_out" "$_qbin" "$_edk2" "$GATE_ROOT" "$SMP" "$T" << 'PYEOF'
import json, math, os, re, select, subprocess, sys, time
from pathlib import Path

out, qbin, edk2, root, smp, tmp = sys.argv[1:7]
out = Path(out); tmp = Path(tmp)
sys.path.insert(0, os.path.join(root, "tools", "tests", "desktop-e2e"))
from qmp_driver import PANIC_PATTERNS, QMPDriver, load_ppm

SCALE = 2
W, H = 1280, 800
PW, PH = W * SCALE, H * SCALE
PARK = (1180.0, 400.0)

# Read the shared CSD titlebar metrics so the zoom-button click follows the
# same traffic-light layout NSThemeFrame and SkyLightServer use.
def hm_pt(name, default):
    m = re.search(rf"#define\s+{name}\s+([0-9.]+)", Path(root, "include/eden/HarmonyMetrics.h").read_text())
    return float(m.group(1)) if m else default

CTRL_SIZE = hm_pt("HM_CSD_CONTROL_SIZE_PT", 16.0)
CTRL_GAP = hm_pt("HM_CSD_CONTROL_GAP_PT", 4.0)
CTRL_INSET = hm_pt("HM_CSD_CONTROL_INSET_PT", 6.0)
TITLEBAR_H = hm_pt("HM_CSD_TITLEBAR_HEIGHT_PT", 28.0)
ZOOM_X = CTRL_INSET + 2.0 * (CTRL_SIZE + CTRL_GAP) + CTRL_SIZE * 0.5
CONTROL_Y = TITLEBAR_H * 0.5

esp = str(tmp / "gate.esp.img")
hfs = str(tmp / "gate.hfs.img")
qmp_prefix = str(out / "qmp")
for suf in (".in", ".out"):
    pf = qmp_prefix + suf
    if os.path.exists(pf): os.unlink(pf)
    os.mkfifo(pf)

argv = [
    qbin, "-M", "virt,gic-version=3,highmem=on",
    "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", str(smp),
    "-bios", edk2,
    "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
    "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
    "-device", "ahci,id=ahci0",
    "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
    "-device", "ide-hd,drive=root,bus=ahci0.0",
    "-device", f"virtio-gpu-pci,xres={PW},yres={PH}",
    "-device", "virtio-keyboard-pci,id=vkbd",
    "-device", "virtio-tablet-pci,id=vtab",
    "-chardev", f"pipe,id=qmp0,path={qmp_prefix}",
    "-mon", "chardev=qmp0,mode=control",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]
ser_path = out / "serial.log"
ser = open(ser_path, "wb", buffering=0)
qerr = open(out / "qemu.log", "wb")
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                        stderr=qerr, bufsize=0)
(out / "qemu.pid").write_text(str(proc.pid))
qmp = QMPDriver.connect_pipe(qmp_prefix)
buf = bytearray()

def pump_until(pattern, timeout_s=30.0, start_pos=None):
    if start_pos is None: start_pos = len(buf)
    t0 = time.monotonic()
    while time.monotonic() - t0 < timeout_s:
        if proc.poll() is not None: return None
        r, _, _ = select.select([proc.stdout], [], [], 0.2)
        if r:
            ch = os.read(proc.stdout.fileno(), 8192)
            if not ch: return None
            ser.write(ch); buf.extend(ch)
        txt = buf[start_pos:].decode("utf-8", "replace")
        m = re.search(pattern, txt)
        if m: return m
    return None

def send_cmd(cmd):
    proc.stdin.write((cmd + "\n").encode("utf-8")); proc.stdin.flush()

def run_guest_cmd(cmd, tag, timeout_s=20.0):
    pos = len(buf)
    send_cmd(f"{cmd}; printf '\\n%s_%s\\n' {tag} DONE")
    pump_until(rf"{tag}_DONE", timeout_s=timeout_s, start_pos=pos)
    raw = buf[pos:].decode("utf-8", "replace")
    return re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw).replace("\r", "")

def clean_text():
    return re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf.decode("utf-8", "replace")).replace("\r", "")

def query_win(app_name, tag):
    chunk = run_guest_cmd(f"/usr/local/bin/p1_live_149_query '{app_name}'", tag)
    m = re.search(r"WIN_RECT wid=(\d+) x=(-?\d+) y=(-?\d+) w=(\d+) h=(\d+) titled=(\d+)", chunk)
    if not m: return None
    return {"wid": int(m.group(1)), "x": int(m.group(2)), "y": int(m.group(3)),
            "w": int(m.group(4)), "h": int(m.group(5)), "titled": int(m.group(6))}

def wait_win(app_name, tag, min_w=100, tries=25):
    w = None
    for _ in range(tries):
        time.sleep(0.5)
        w = query_win(app_name, f"{tag}_Q")
        if w and w["w"] >= min_w: return w
    return w

def click(x, y, hold=0.08):
    qmp.move_abs(x, y, sw=W, sh=H); time.sleep(0.12)
    qmp.button("left", True); time.sleep(hold); qmp.button("left", False)
    time.sleep(0.25)

def dock_layout():
    ms = list(re.finditer(r"DOCK-LAYOUT\s+(\{[^\r\n]*\})", clean_text()))
    for m in reversed(ms):
        try:
            d = json.loads(m.group(1))
            if isinstance(d, dict) and d.get("tiles"): return d
        except Exception:
            pass
    return None

def dock_click(name):
    lay = dock_layout()
    if not lay: return False
    for t in lay.get("tiles", []):
        if str(t.get("name", "")).lower() == name.lower():
            click(float(t.get("cx", 0)), float(lay.get("tile_cy", 0)))
            time.sleep(0.35)
            return True
    return False

def raise_app(name, tag, min_w=100, tries=6):
    for _ in range(tries):
        dock_click(name)
        time.sleep(0.45)
        w = query_win(name, f"{tag}_Q")
        if w and w["w"] >= min_w:
            return w
    return None

def perf_trigger(value, tag, pattern, timeout_s=6.0):
    # SIGUSR2 interrupts the idle kqueue wait so the compositor polls
    # /tmp/.eden_perf_reset without painting an extra wake-up frame.
    n = len(buf)
    run_guest_cmd(
        f"echo {value} > /tmp/.eden_perf_reset; "
        "kill -USR2 $(ps -axo pid,comm | awk '/[S]kyLightServer/ {print $1; exit}')",
        tag, timeout_s=12.0)
    if not pump_until(pattern, timeout_s=timeout_s, start_pos=max(0, n - 512)):
        raise RuntimeError(f"SkyLightServer did not acknowledge perf reset {value}")
    time.sleep(0.1)

def reset_scenario(name):
    perf_trigger(name, f"RST_{name}", rf"NEON-CA perf-reset scenario={re.escape(name)}\b")
    time.sleep(0.1)

def flush_perf():
    perf_trigger("end", "PERF_FLUSH", r"NEON-CA perf-reset scenario=end\b")

checks = []
def report(name, cond, detail=""):
    st = "PASS" if cond else "FAIL"
    line = f"CHECK {name}: {st}" + (f" # {detail}" if detail else "")
    checks.append(line)
    print(f"  [arm64-149] {line}", flush=True)

def read_blur_enabled():
    outt = run_guest_cmd(
        "defaults read org.edenos.Harmony EnableBackdropBlur 2>/dev/null || echo 0",
        "BLURVAL", timeout_s=10.0)
    m = re.search(r"(?:^|\n)(1|true|TRUE|YES|0|false|FALSE|NO)\s*(?:\r?\n|$)", outt)
    return bool(m and m.group(1).lower() in ("1", "true", "yes"))

def ppm_compare_region(p1, p2, rect, tol=4):
    img1 = load_ppm(p1); img2 = load_ppm(p2)
    w1, h1, b1 = img1.width, img1.height, img1.rgb
    w2, h2, b2 = img2.width, img2.height, img2.rgb
    if (w1, h1) != (w2, h2):
        return (0, 1 << 30, 0)
    x0, y0, x1, y1 = rect
    x0 = max(0, min(w1, int(x0))); x1 = max(0, min(w1, int(x1)))
    y0 = max(0, min(h1, int(y0))); y1 = max(0, min(h1, int(y1)))
    checked = 0; bad = 0
    row = w1 * 3
    for y in range(y0, y1):
        off = y * row + x0 * 3
        end = y * row + x1 * 3
        r1 = b1[off:end]; r2 = b2[off:end]
        if r1 == r2:
            checked += (x1 - x0)
            continue
        for i in range(0, len(r1), 3):
            checked += 1
            if max(abs(r1[i]-r2[i]), abs(r1[i+1]-r2[i+1]), abs(r1[i+2]-r2[i+2])) > tol:
                bad += 1
    return (checked, bad, 0)

try:
    if not pump_until(r"login:", timeout_s=120.0, start_pos=0):
        raise RuntimeError("Timed out waiting for login:")
    pos = len(buf); send_cmd("root")
    pump_until(r"(root@localhost|~ #|~#|\$ )", timeout_s=15.0, start_pos=pos)
    time.sleep(0.8)
    pump_until(r"LOGINWINDOW: login screen ready", timeout_s=30.0, start_pos=0)
    unlock_pos = len(buf)
    qmp.type_text("edenpass"); time.sleep(0.2); qmp.press_return()
    pump_until(r"LOGINWINDOW: desktop session ready", timeout_s=25.0, start_pos=unlock_pos)
    time.sleep(1.5)

    atlas_chk = run_guest_cmd(
        "'/System/Library/CoreServices/Atlas.app/Contents/MacOS/Atlas' >/tmp/atlas149.log 2>&1 & "
        "echo ATLAS_PID=$!", "L_ATLAS")
    am = re.search(r"ATLAS_PID=(\d+)", atlas_chk); atlas_pid = int(am.group(1)) if am else 0
    atlas = wait_win("Atlas", "ATLAS0", min_w=600)
    ss_chk = run_guest_cmd(
        "'/System/Applications/System Settings.app/Contents/MacOS/System Settings' --pane appearance "
        ">/tmp/ss149.log 2>&1 & echo SS_PID=$!", "L_SS")
    sm = re.search(r"SS_PID=(\d+)", ss_chk); ss_pid = int(sm.group(1)) if sm else 0
    ss = wait_win("System Settings", "SS0", min_w=600)
    report("apps_launched", bool(atlas and ss and atlas_pid and ss_pid),
           f"atlas={atlas} pid={atlas_pid} ss={ss} pid={ss_pid}")
    if not atlas or not ss:
        raise RuntimeError("Atlas or System Settings did not open")

    ox, oy = ss["x"] / SCALE, ss["y"] / SCALE
    coords = {
        "Modern": (ox + 467.0, oy + 299.0),
        "Classic": (ox + 557.0, oy + 299.0),
        "Light": (ox + 448.0, oy + 198.0),
        "Dark": (ox + 553.0, oy + 198.0),
        "Blur": (ox + 581.0, oy + 475.0),
    }

    # Zoom, resize and Dock hover use the default desktop (Blur OFF); the
    # blur_switch scenario below turns Blur ON and OFF through the real switch.
    dock_click("System Settings")
    time.sleep(0.3)
    blur_on = read_blur_enabled()
    for attempt in range(3):
        if not blur_on: break
        click(*coords["Blur"]); time.sleep(0.6)
        blur_on = read_blur_enabled()
    report("settings_blur_default_off", not blur_on, f"attempts={attempt+1}")

    # 1. Theme family + Light/Dark switches
    reset_scenario("theme_switch")
    for _ in range(4):
        for key in ("Classic", "Modern", "Dark", "Light"):
            click(*coords[key]); time.sleep(0.28)
    qmp.move_abs(*PARK, sw=W, sh=H); time.sleep(0.2)
    flush_perf()

    # 2. Backdrop blur switch on/off (starts and ends OFF)
    reset_scenario("blur_switch")
    for _ in range(4):
        click(*coords["Blur"]); time.sleep(0.32)
        click(*coords["Blur"]); time.sleep(0.32)
    flush_perf()

    # Save blur-ON visual reference for PR evidence, then restore default OFF.
    click(*coords["Blur"]); time.sleep(0.5)
    qmp.move_abs(*PARK, sw=W, sh=H); time.sleep(0.3)
    qmp.screendump(str(out / "shots" / "desktop_blur_on.png"))
    click(*coords["Blur"]); time.sleep(0.5)

    # 3. Atlas zoom + geometry vs Dock pill top
    at0 = raise_app("Atlas", "ATLAS_PREZOOM", min_w=600)
    report("atlas_raised", at0 is not None, f"at0={at0}")
    atz = None
    if at0:
        zx, zy = at0["x"] / SCALE + ZOOM_X, at0["y"] / SCALE + CONTROL_Y
        reset_scenario("atlas_zoom")
        click(zx, zy); time.sleep(0.6)
        atz = query_win("Atlas", "ATLAS_ZOOMED")
        qmp.move_abs(*PARK, sw=W, sh=H); time.sleep(0.25)
        qmp.screendump(str(out / "shots" / "atlas_zoomed.png"))
        if atz:
            uzx, uzy = atz["x"] / SCALE + ZOOM_X, atz["y"] / SCALE + CONTROL_Y
            for _ in range(2):
                click(uzx, uzy); time.sleep(0.55)
                click(zx, zy); time.sleep(0.55)
            # Leave Atlas unzoomed so the later no-stretch resize has room to grow.
            click(uzx, uzy); time.sleep(0.65)
        flush_perf()
    lay = dock_layout()
    if at0 and atz and lay:
        z_bottom = (atz["y"] + atz["h"]) / SCALE
        pill_top = float(lay["pill"][1])
        gap = abs(z_bottom - pill_top)
        report("atlas_zoom_geometry", atz["w"] > at0["w"] and gap <= 3.0,
               f"pre=({at0['x']},{at0['y']},{at0['w']},{at0['h']}) "
               f"zoomed=({atz['x']},{atz['y']},{atz['w']},{atz['h']}) "
               f"bottom={z_bottom:.1f} pill_top={pill_top:.1f} gap={gap:.1f}")
    else:
        report("atlas_zoom_geometry", False, f"at0={at0} atz={atz} layout={bool(lay)}")

    # 4. Live window resize (Settings right edge, blur on)
    ssr = raise_app("System Settings", "SS_PRE_RESIZE", min_w=600)
    report("settings_raised", ssr is not None, f"ssr={ssr}")
    reset_scenario("window_resize")
    if ssr:
        rx = ssr["x"] / SCALE + ssr["w"] / SCALE - 1.5
        ry = ssr["y"] / SCALE + ssr["h"] / SCALE * 0.5
        qmp.move_abs(rx, ry, sw=W, sh=H); time.sleep(0.12)
        qmp.button("left", True); time.sleep(0.08)
        for i in range(1, 13):
            qmp.move_abs(rx + i * 8.0, ry, sw=W, sh=H); time.sleep(0.018)
        for i in range(12, 0, -1):
            qmp.move_abs(rx + i * 8.0, ry, sw=W, sh=H); time.sleep(0.018)
        qmp.button("left", False); time.sleep(0.3)
    flush_perf()

    # 5. Dock hover sweep
    reset_scenario("dock_hover")
    lay = dock_layout()
    tiles = [t for t in (lay or {}).get("tiles", []) if not str(t.get("kind", "")).startswith("stack_")]
    if tiles:
        xs = [int(round(float(t["cx"]))) for t in tiles]
        ty = int(round(float(lay["tile_cy"])))
        for _ in range(2):
            for x in range(min(xs), max(xs) + 1, 10):
                qmp.move_abs(x, ty, sw=W, sh=H); time.sleep(0.016)
            for x in range(max(xs), min(xs) - 1, -10):
                qmp.move_abs(x, ty, sw=W, sh=H); time.sleep(0.016)
    qmp.move_abs(*PARK, sw=W, sh=H); time.sleep(0.2)
    flush_perf()

    # 6. Deterministic no-stretch resize check: freeze the Atlas client so its
    # backing surface stays at the old size while the server frame grows.
    atr0 = raise_app("Atlas", "STRETCH_PRE", min_w=600)
    qmp.move_abs(*PARK, sw=W, sh=H); time.sleep(0.4)
    if atr0 and atr0["w"] / SCALE > W - 100:
        # Still zoomed: restore the pre-zoom geometry first.
        click(atr0["x"] / SCALE + 66.0, atr0["y"] / SCALE + 14.0); time.sleep(0.6)
        atr0 = query_win("Atlas", "STRETCH_PRE2") or atr0
    report("resize_precondition", atr0 is not None and atr0["w"] / SCALE <= W - 100,
           f"atr0={atr0}")
    base_ppm = out / "shots" / "resize_frozen_before.ppm"
    qmp.execute("screendump", {"filename": str(base_ppm)})
    if atr0 and atlas_pid:
        run_guest_cmd(f"kill -STOP {atlas_pid}", "STOP_ATLAS", timeout_s=8.0)
        erx = atr0["x"] / SCALE + atr0["w"] / SCALE - 1.5
        ery = atr0["y"] / SCALE + atr0["h"] / SCALE * 0.5
        atr1 = None
        for attempt in range(3):
            qmp.move_abs(erx, ery, sw=W, sh=H); time.sleep(0.12)
            qmp.button("left", True); time.sleep(0.08)
            for i in range(1, 13):
                qmp.move_abs(erx + i * 8.0, ery, sw=W, sh=H); time.sleep(0.02)
            qmp.button("left", False); time.sleep(0.6)
            atr1 = query_win("Atlas", "STRETCH_POST")
            if atr1 and atr1["w"] >= atr0["w"] + 90:
                break
            time.sleep(0.3)
        qmp.move_abs(*PARK, sw=W, sh=H); time.sleep(0.4)
        after_ppm = out / "shots" / "resize_frozen_after.ppm"
        qmp.execute("screendump", {"filename": str(after_ppm)})
        atr1 = query_win("Atlas", "STRETCH_FINAL") or atr1
        run_guest_cmd(f"kill -CONT {atlas_pid}", "CONT_ATLAS", timeout_s=8.0)
        # Compare the opaque client list area only: the title bar re-centers
        # on resize and the translucent sidebar legitimately re-blurs its
        # backdrop, while frozen client content must stay 1:1 unscaled.
        rect = (atr0["x"] + 480, atr0["y"] + 180,
                atr0["x"] + atr0["w"] - 40, atr0["y"] + atr0["h"] - 40)
        checked, bad, _ = ppm_compare_region(base_ppm, after_ppm, rect, tol=4)
        grew = atr1 and atr1["w"] >= atr0["w"] + 90
        report("resize_no_stretch_frozen_client",
               bool(grew and checked > 10000 and bad == 0),
               f"old_w={atr0['w']} new_w={atr1['w'] if atr1 else 0} checked={checked} "
               f"changed={bad} region={rect}")
    else:
        report("resize_no_stretch_frozen_client", False,
               f"atr0={atr0} atlas_pid={atlas_pid}")

    # Final screenshot of resized state for evidence.
    time.sleep(0.4)
    qmp.screendump(str(out / "shots" / "after_resize.png"))

    # 7. Stacking bands (#149 review): a modal alert (level 8) and a floating
    # panel (level 3) keep their real levels and stay above normal windows after
    # another app is raised. Also verify a 1x surface in a 2x window scales.
    spawn_chunk = run_guest_cmd(
        "/usr/local/bin/p1_live_149_query --spawn-test >/tmp/p149_spawn.log 2>&1 & "
        "echo P149_SPAWN_PID=$!", "P149_SPAWN", timeout_s=12.0)
    sm = re.search(r"P149_SPAWN_PID=(\d+)", spawn_chunk)
    probe_pid = int(sm.group(1)) if sm else 0
    time.sleep(0.9)

    def winlist(tag, hit=None):
        cmd = ("/usr/local/bin/p1_live_149_query --winlist" if hit is None else
               f"/usr/local/bin/p1_live_149_query --hitlist {int(hit[0])} {int(hit[1])}")
        chunk = run_guest_cmd(cmd, tag, timeout_s=12.0)
        entries = []
        for line in chunk.splitlines():
            m = re.search(
                r"WINLIST idx=(\d+) wid=(\d+) level=(-?\d+) focused=(\d+) onscreen=(\d+) "
                r"rect=(-?\d+),(-?\d+),(-?\d+),(-?\d+)\|(.*?)\|(.*)$", line)
            if m:
                entries.append({"idx": int(m.group(1)), "wid": int(m.group(2)),
                                "level": int(m.group(3)), "focused": int(m.group(4)),
                                "onscreen": int(m.group(5)),
                                "x": int(m.group(6)), "y": int(m.group(7)),
                                "w": int(m.group(8)), "h": int(m.group(9)),
                                "title": m.group(10), "app": m.group(11)})
        return entries

    before = winlist("P149_WL0")
    by0 = {e["title"]: e for e in before}
    dock_click("System Settings")
    time.sleep(0.7)
    after = winlist("P149_WL1")
    by1 = {e["title"]: e for e in after}
    alert0, panel0 = by0.get("AlertProbe"), by0.get("PanelProbe")
    alert1, panel1 = by1.get("AlertProbe"), by1.get("PanelProbe")
    normal_idxs = [e["idx"] for e in after
                   if e["level"] == 0 and e["title"] not in
                   ("AlertProbe", "PanelProbe", "Scale1xProbe")]
    focused_normal = any(e["focused"] == 1 and e["level"] == 0 for e in after)
    kept_levels = (alert0 is not None and alert0["level"] == 8 and alert1 is not None and
                   alert1["level"] == 8 and panel0 is not None and panel0["level"] == 3 and
                   panel1 is not None and panel1["level"] == 3)
    above_normal = bool(alert1 and panel1 and normal_idxs and
                        alert1["idx"] > max(normal_idxs) and
                        panel1["idx"] > max(normal_idxs))
    report("alert_and_floating_panel_keep_levels",
           bool(probe_pid and kept_levels and focused_normal and above_normal),
           f"alert0={alert0 and alert0['level']} alert1={alert1 and alert1['level']} "
           f"panel0={panel0 and panel0['level']} panel1={panel1 and panel1['level']} "
           f"focused_normal={focused_normal} normal_idxs={normal_idxs} "
           f"alert_idx={alert1 and alert1['idx']} panel_idx={panel1 and panel1['idx']}")
    def is_rgb(c, r, g, b):
        return abs(c[0] - r) < 50 and abs(c[1] - g) < 50 and abs(c[2] - b) < 50

    def quadrants_fill(ppm_path, rect):
        img = load_ppm(ppm_path)
        def sample(px, py):
            off = py * img.width * 3 + px * 3
            return (img.rgb[off], img.rgb[off + 1], img.rgb[off + 2])
        sx, sy, sw_, sh_ = rect
        pts = [sample(sx + sw_ // 4, sy + sh_ // 4),
               sample(sx + (3 * sw_) // 4, sy + sh_ // 4),
               sample(sx + sw_ // 4, sy + (3 * sh_) // 4),
               sample(sx + (3 * sw_) // 4, sy + (3 * sh_) // 4)]
        return (is_rgb(pts[0], 255, 0, 0) and is_rgb(pts[1], 0, 255, 0) and
                is_rgb(pts[2], 0, 0, 255) and is_rgb(pts[3], 255, 255, 0)), pts

    scale = by1.get("Scale1xProbe") or by0.get("Scale1xProbe")
    scale_ppm = out / "shots" / "scale_1x.ppm"
    qmp.execute("screendump", {"filename": str(scale_ppm)})
    if scale:
        scaled, pts = quadrants_fill(scale_ppm, (scale["x"], scale["y"], scale["w"], scale["h"]))
        report("scale_1x_surface_on_2x_screen", bool(scaled),
               f"rect=({scale['x']},{scale['y']},{scale['w']},{scale['h']}) pts={pts}")
    else:
        report("scale_1x_surface_on_2x_screen", False, "Scale1xProbe missing from WINLIST")

    def wait_slow(title, dims, tag):
        needle = f"SLOW_UPDATE {title} {dims}"
        for _ in range(25):
            chunk = run_guest_cmd("cat /tmp/p149_spawn.log 2>/dev/null || true", tag,
                                  timeout_s=8.0)
            if needle in chunk:
                return True
            time.sleep(0.15)
        return False

    def slow_mid_ok(ppm_path, rect, content_w):
        img = load_ppm(ppm_path)
        def sample(px, py):
            off = py * img.width * 3 + px * 3
            return (img.rgb[off], img.rgb[off + 1], img.rgb[off + 2])
        sx, sy, sw_, sh_ = rect
        top = sy + sh_ // 4
        bot = sy + (3 * sh_) // 4
        pts = [sample(sx + 84, top), sample(sx + content_w // 2 + 12, top),
               sample(sx + 84, bot), sample(sx + (3 * content_w) // 4, bot),
               sample(sx + sw_ - 16, top)]
        quad = [(255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 0)]
        right_uncovered = not any(is_rgb(pts[4], *c) for c in quad)
        ok = (is_rgb(pts[0], *quad[0]) and is_rgb(pts[1], *quad[1]) and
              is_rgb(pts[2], *quad[2]) and is_rgb(pts[3], *quad[3]) and right_uncovered)
        return ok, pts

    # Two live but slow clients: one 1x surface, one 2x surface. Each sends a
    # mid-drag surface at W1, then the drag grows to W2 before its final
    # surface arrives. Mid-drag content must stay at W1's start scale and
    # anchor (no stretch); after mouse-up it must fill W2.
    for idx, (title, scale_lbl, hold_final) in enumerate(
            (("Slow1xProbe", "1x", False), ("Slow2xProbe", "2x", True))):
        rw0 = by1.get(title) or by0.get(title)
        if not rw0:
            report(f"resize_slow_{scale_lbl}_no_stretch_mid_drag", False, "probe missing")
            report(f"resize_slow_{scale_lbl}_fills_after_resize", False, "probe missing")
            continue
        erx = rw0["x"] / SCALE + rw0["w"] / SCALE - 1.5
        ery = rw0["y"] / SCALE + rw0["h"] / SCALE * 0.5
        qmp.move_abs(erx, ery, sw=W, sh=H); time.sleep(0.15)
        qmp.button("left", True); time.sleep(0.08)
        steps1, steps2, step = 6, 6, 8.0
        for i in range(1, steps1 + 1):
            qmp.move_abs(erx + i * step, ery, sw=W, sh=H); time.sleep(0.02)
        w1 = rw0["w"] + steps1 * int(step * SCALE)
        w2 = rw0["w"] + (steps1 + steps2) * int(step * SCALE)
        got1 = wait_slow(title, f"{w1}x{rw0['h']}", f"P149_S1_{idx}")
        for i in range(steps1 + 1, steps1 + steps2 + 1):
            qmp.move_abs(erx + i * step, ery, sw=W, sh=H); time.sleep(0.02)
        time.sleep(0.2)
        mid_ppm = out / "shots" / f"resize_slow_mid_{scale_lbl}.ppm"
        qmp.execute("screendump", {"filename": str(mid_ppm)})
        mid_win = next((e for e in winlist(f"P149_SM_{idx}") if e["title"] == title), None)
        if mid_win and got1 and mid_win["w"] >= w2 - 2:
            mid_ok, mid_pts = slow_mid_ok(mid_ppm, (mid_win["x"], mid_win["y"],
                                                    mid_win["w"], mid_win["h"]), w1)
            report(f"resize_slow_{scale_lbl}_no_stretch_mid_drag", bool(mid_ok),
                   f"w1={w1} w2={mid_win['w']} pts={mid_pts}")
        else:
            report(f"resize_slow_{scale_lbl}_no_stretch_mid_drag", False,
                   f"got1={got1} mid_win={mid_win}")
        if hold_final:
            got2 = wait_slow(title, f"{w2}x{rw0['h']}", f"P149_S2_{idx}")
            qmp.button("left", False); time.sleep(0.35)
        else:
            qmp.button("left", False)
            got2 = wait_slow(title, f"{w2}x{rw0['h']}", f"P149_S2_{idx}")
        qmp.move_abs(*PARK, sw=W, sh=H); time.sleep(0.45)
        fin_win = next((e for e in winlist(f"P149_SF_{idx}") if e["title"] == title), None)
        fin_ppm = out / "shots" / f"resize_slow_final_{scale_lbl}.ppm"
        qmp.execute("screendump", {"filename": str(fin_ppm)})
        if got2 and fin_win and fin_win["w"] >= w2 - 2:
            fills, pts = quadrants_fill(fin_ppm, (fin_win["x"], fin_win["y"],
                                                  fin_win["w"], fin_win["h"]))
            report(f"resize_slow_{scale_lbl}_fills_after_resize", bool(fills),
                   f"w2={fin_win['w']} pts={pts}")
        else:
            report(f"resize_slow_{scale_lbl}_fills_after_resize", False,
                   f"got2={got2} fin_win={fin_win}")

    # Top-of-screen probes: popup level 101 and full-screen level 1000 at y=0
    # must stay normal high-level windows, while explicit menubar extras
    # (probe and SystemUIServer's real menu bar) keep menubar_extra handling.
    run_guest_cmd(
        "/usr/local/bin/p1_live_149_query --top-test >/tmp/p149_top.log 2>&1 & "
        "echo P149_TOP_PID=$!", "P149_TOP", timeout_s=12.0)
    time.sleep(0.8)
    hit_popup = winlist("P149_HIT0", hit=(700, 30))
    hit_bar = winlist("P149_HIT1", hit=(2250, 20))
    hit_menu = winlist("P149_HIT2", hit=(10, 20))
    popup_e = next((e for e in hit_popup if e["title"] == "Popup101Probe"), None)
    saver_e = next((e for e in hit_popup if e["title"] == "ScreenSaver1000Probe"), None)
    bar_leak = any(e["title"] == "MenuBarExtraProbe" for e in hit_bar)
    saver_bar = next((e for e in hit_bar if e["title"] == "ScreenSaver1000Probe"), None)
    menu_leak = any(e["app"] == "SystemUIServer" and e["onscreen"] == 1 for e in hit_menu)
    saver_menu = next((e for e in hit_menu if e["title"] == "ScreenSaver1000Probe"), None)
    report("popup_and_screensaver_not_menubar_extra",
           bool(popup_e and popup_e["level"] == 101 and popup_e["y"] == 0 and saver_e and
                saver_e["level"] == 1000 and saver_e["y"] == 0 and saver_bar and saver_menu and
                not bar_leak and not menu_leak),
           f"popup={popup_e and (popup_e['level'], popup_e['y'])} "
           f"saver={saver_e and (saver_e['level'], saver_e['y'])} "
           f"saver_bar={bool(saver_bar)} saver_menu={bool(saver_menu)} "
           f"explicit_bar_leak={bar_leak} real_menubar_leak={menu_leak}")
finally:
    try: run_guest_cmd("killall 'System Settings' Atlas p1_live_149_query 2>/dev/null || true", "CLEANUP", timeout_s=8.0)
    except Exception: pass
    try: qmp.quit()
    except Exception: pass
    try: qmp.close()
    except Exception: pass
    try:
        proc.terminate(); proc.wait(timeout=5)
    except Exception:
        try: proc.kill()
        except Exception: pass
    ser.close(); qerr.close()

(out / "ptr.checks.out").write_text("\n".join(checks) + "\n")
(out / "run.log").write_bytes(buf)
clean = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf.decode("utf-8", "ignore")).replace("\r", "")
(out / "serial.clean.log").write_text(clean)
PYEOF

cat "$_out/ptr.checks.out"
_ptr_fails=$(grep -c ": FAIL" "$_out/ptr.checks.out" 2>/dev/null || true)
[ "$_ptr_fails" -eq 0 ] || gate_die "[arm64] #149 functional checks FAILED ($_ptr_fails failures)"
gate_assert_serial_clean "$_out/serial.clean.log"

MAX_LOAD_ARGS=""
[ -z "$MAX_LOAD" ] || MAX_LOAD_ARGS="--max-load $MAX_LOAD"
gate_info "[eval] Desktop scenario frame-time budgets (avg<=8.0ms, p99<=16.7ms)"
eval_rc=0
# shellcheck disable=SC2086
python3 "$PROBE" --desktop-scenarios --run-log "$_out/run.log" --smp "$SMP" \
    $MAX_LOAD_ARGS --json-out "$GATE_OUT/p1-live-149-desktop-perf.json" \
    || eval_rc=$?
if [ "$eval_rc" -eq 2 ]; then
    gate_info "NOT MEASURED (busy host; exit 2, never PASS)"
    exit 2
elif [ "$eval_rc" -ne 0 ]; then
    gate_die "[arm64] Desktop frame-time budgets FAILED (rc=$eval_rc)"
fi

gate_info "ALL PASS (FAILS=0)"
