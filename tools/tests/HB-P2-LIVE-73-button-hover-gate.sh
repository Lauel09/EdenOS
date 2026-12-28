#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P2-LIVE-73-button-hover-gate.sh -- Host macOS oracle + headless arm64 HVF
# differential gate for P2-LIVE-73 (per-button titlebar hover & press tracking
# in SkyLightServer and NSThemeFrame).
#
# Usage:
#   sh tools/tests/HB-P2-LIVE-73-button-hover-gate.sh [--arch arm64] [--host-only]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "P2-LIVE-73-button-hover" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/appkit/p2_live_73_button_hover_test.m"
[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

HOST_SDK=$(xcrun --sdk macosx --show-sdk-path)
[ -d "$HOST_SDK" ] || gate_die "macOS SDK not found"

mkdir -p "$GATE_OUT"
HOST_BIN="$GATE_OUT/p2_live_73_button_hover_host"
HOST_OUT="$GATE_OUT/host.probe.out"

gate_info "[host] Compiling macOS oracle apitest"
xcrun clang -isysroot "$HOST_SDK" -O2 -Wno-deprecated-declarations \
    -fobjc-exceptions -framework AppKit -framework Foundation \
    "$PROBE_SRC" -o "$HOST_BIN"

gate_info "[host] Running macOS oracle apitest"
"$HOST_BIN" > "$HOST_OUT" 2>&1 || {
    cat "$HOST_OUT" >&2
    gate_die "[host] macOS oracle apitest FAILED (test must pass on macOS first)"
}
cat "$HOST_OUT"
grep -q "^SUMMARY: FAILS=0$" "$HOST_OUT" \
    || gate_die "[host] macOS oracle did not report SUMMARY: FAILS=0"
echo "CHECK host_oracle_pass: PASS"

if [ "$GATE_HOST_ONLY" -eq 1 ]; then
    echo "PASS: HB-P2-LIVE-73-button-hover-gate --host-only (FAILS=0)"
    exit 0
fi

[ "$GATE_ARCHES" = "arm64" ] \
    || gate_die "Guest VM boots are restricted to --arch arm64 only (got: $GATE_ARCHES)"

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
mkdir -p "$_out"
gate_arch_vars "arm64"
_sys="$EDEN_SYSROOT"
_clang="$GATE_TC/usr/bin/clang"
_ld="$GATE_TC/usr/bin/ld64"
[ -x "$_clang" ] || gate_die "EdenOS clang missing: $_clang"
[ -x "$_ld" ] || gate_die "EdenOS ld64 missing: $_ld"

_qbin=$(command -v qemu-system-aarch64 2>/dev/null || true)
[ -n "$_qbin" ] || gate_die "qemu-system-aarch64 not found in PATH"
_edk2=$(find_edk2 "$_qbin" "edk2-aarch64-code.fd") || gate_die "edk2-aarch64-code.fd not found"

cleanup_gate() {
    if [ -f "$_out/qemu.pid" ]; then
        _qp=$(cat "$_out/qemu.pid" 2>/dev/null || true)
        if [ -n "$_qp" ]; then
            kill "$_qp" 2>/dev/null || true
        fi
        rm -f "$_out/qemu.pid"
    fi
    rm -f "$_out/qmp.in" "$_out/qmp.out" "$_out/gate.esp.img" "$_out/gate.hfs.img" "$_out/gate.img"
    release_bootslot
}

# 1. Cross-compile stock-SDK apitest for arm64
_probe_bin="$_out/p2_live_73_button_hover_probe"
gate_info "[arm64] Cross-compiling stock-SDK apitest"
xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -O2 -Wno-deprecated-declarations -fobjc-exceptions \
    -framework AppKit -framework Foundation \
    "$PROBE_SRC" -o "$_probe_bin"
gate_verify_bin "arm64" "$_probe_bin"

# 2. Compile tiny in-guest SkyLightServer hover/press query helper (CA_MSG_WIN_GET_STATE)
_hq_src="$_out/p2_live_73_hover_query.m"
_hq_bin="$_out/p2_live_73_hover_query"
cat > "$_hq_src" << 'CEOF'
#import <Foundation/Foundation.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <dlfcn.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CA_RENDER_SERVICE_NAME "com.apple.CARenderServer"
#define CA_MSG_WIN_GET_STATE 50115
#define CA_TITLE_MAX 64

typedef uint32_t (*sls_main_conn_fn)(void);
typedef int (*sls_query_wm_fn)(uint32_t cid, uint32_t *outFocusedWid, uint32_t *outWinCount,
                               uint32_t *outVisCount, uint32_t *outSwitcher, char *outActiveApp,
                               size_t appLen, char *outActiveMenu, size_t menuLen);

typedef struct {
    mach_msg_header_t header;
    uint32_t wid;
} win_state_req_t;

typedef struct {
    mach_msg_header_t header;
    int32_t status;
    uint32_t wid;
    int32_t x;
    int32_t y;
    int32_t w;
    int32_t h;
    uint32_t onscreen;
    uint32_t titled;
    uint32_t focused;
    uint32_t closed_by_wm;
    uint64_t z_order;
    int32_t cursor_x;
    int32_t cursor_y;
    uint32_t cursor_btn;
    uint32_t focused_wid;
    uint32_t event_seq;
    char active_title[CA_TITLE_MAX];
    uint32_t hover_button;
    uint32_t pressed_button;
    mach_msg_trailer_t trailer;
} win_state_rep_t;

int main(int argc, char **argv) {
    const char *needle = (argc > 1) ? argv[1] : "System Settings";
    void *h = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight", RTLD_LAZY);
    if (!h)
        return 1;
    sls_main_conn_fn mainConn = (sls_main_conn_fn)dlsym(h, "SLSMainConnectionID");
    sls_query_wm_fn queryWM = (sls_query_wm_fn)dlsym(h, "SLSQueryWMState");
    if (!mainConn || !queryWM)
        return 2;

    uint32_t cid = mainConn();
    uint32_t fwid = 0, wcnt = 0, vcnt = 0, sw = 0;
    char app[128];
    char menu[128];
    memset(app, 0, sizeof(app));
    memset(menu, 0, sizeof(menu));
    if (queryWM(cid, &fwid, &wcnt, &vcnt, &sw, app, sizeof(app), menu, sizeof(menu)) != 0)
        return 3;
    if (fwid == 0 || (needle[0] != '\0' && strstr(app, needle) == NULL)) {
        printf("HOVER_NONE focused=%u app=%s\n", fwid, app);
        return 5;
    }

    mach_port_t srv = MACH_PORT_NULL;
    if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &srv) != KERN_SUCCESS ||
        srv == MACH_PORT_NULL)
        return 6;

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
    if (kr != KERN_SUCCESS) {
        mach_port_destroy(mach_task_self(), reply);
        return 8;
    }

    win_state_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    kr = mach_msg(&rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rep), reply, 2000,
                  MACH_PORT_NULL);
    mach_port_destroy(mach_task_self(), reply);
    if (kr != KERN_SUCCESS)
        return 9;

    int hover_btn = -1;
    int pressed_btn = -1;
    if (rep.header.msgh_size >= offsetof(win_state_rep_t, pressed_button) + sizeof(uint32_t)) {
        hover_btn = (int)rep.hover_button;
        pressed_btn = (int)rep.pressed_button;
    }
    printf("HOVER_WIN wid=%u x=%d y=%d w=%d h=%d titled=%u cursor_x=%d cursor_y=%d "
           "hover_btn=%d pressed_btn=%d app=%s\n",
           rep.wid, rep.x, rep.y, rep.w, rep.h, rep.titled, rep.cursor_x, rep.cursor_y,
           hover_btn, pressed_btn, app);
    return 0;
}
CEOF

gate_info "[arm64] Compiling SkyLightServer hover-query helper"
xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -O2 -Wno-deprecated-declarations -framework Foundation \
    "$_hq_src" -o "$_hq_bin"
gate_verify_bin "arm64" "$_hq_bin"

# 3. Build a temporary staging root and boot image
gate_info "[arm64] Staging binaries and building cold boot image"
gate_acquire_lock
_stage="$_out/stage-root"
rm -rf "$_stage"
cp -a "$_sys" "$_stage"
mkdir -p "$_stage/usr/local/bin"
cp -f "$_probe_bin" "$_stage/usr/local/bin/p2_live_73_button_hover_probe"
cp -f "$_hq_bin" "$_stage/usr/local/bin/p2_live_73_hover_query"
chmod +x "$_stage/usr/local/bin/p2_live_73_button_hover_probe" \
         "$_stage/usr/local/bin/p2_live_73_hover_query"

sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real \
    --root "$_stage" --boot-args "serial=3" \
    -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1 || {
    tail -n 40 "$_out/mkimage.log" >&2
    rm -rf "$_stage"
    gate_release_lock
    gate_die "[arm64] mkimage.sh failed"
}
rm -rf "$_stage"
gate_release_lock

trap cleanup_gate INT TERM EXIT

acquire_bootslot
gate_info "[arm64] Booting QEMU HVF for apitest + real-pointer titlebar hover check (slot=$BOOTSLOT)"

python3 - "$_out" "$_qbin" "$_edk2" "$GATE_ROOT" << 'PYEOF'
import os, re, select, subprocess, sys, time

out, qbin, edk2, root = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
sys.path.insert(0, os.path.join(root, "tools", "tests", "desktop-e2e"))
from qmp_driver import QMPDriver

esp = os.path.join(out, "gate.esp.img")
hfs = os.path.join(out, "gate.hfs.img")
qmp_prefix = os.path.join(out, "qmp")
for suf in (".in", ".out"):
    pf = qmp_prefix + suf
    if os.path.exists(pf):
        os.unlink(pf)
    os.mkfifo(pf)

argv = [
    qbin, "-M", "virt,gic-version=3,highmem=on",
    "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
    "-bios", edk2,
    "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
    "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
    "-device", "ahci,id=ahci0",
    "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
    "-device", "ide-hd,drive=root,bus=ahci0.0",
    "-device", "virtio-gpu-pci,xres=1280,yres=800",
    "-device", "virtio-keyboard-pci,id=vkbd",
    "-device", "virtio-tablet-pci,id=vtab",
    "-chardev", f"pipe,id=qmp0,path={qmp_prefix}",
    "-mon", "chardev=qmp0,mode=control",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

ser_path = os.path.join(out, "serial.log")
clean_path = os.path.join(out, "serial.clean.log")
eden_out_path = os.path.join(out, "eden.probe.out")
ptr_out_path = os.path.join(out, "ptr.checks.out")

ser = open(ser_path, "wb", buffering=0)
qerr = open(os.path.join(out, "qemu.log"), "wb")
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=qerr, bufsize=0)
open(os.path.join(out, "qemu.pid"), "w").write(str(proc.pid))

qmp = QMPDriver.connect_pipe(qmp_prefix)
buf = bytearray()

def pump_until(pattern, timeout_s=30.0, start_pos=None):
    if start_pos is None:
        start_pos = len(buf)
    t0 = time.monotonic()
    while time.monotonic() - t0 < timeout_s:
        if proc.poll() is not None:
            return None
        r, _, _ = select.select([proc.stdout], [], [], 0.2)
        if r:
            ch = os.read(proc.stdout.fileno(), 8192)
            if not ch:
                return None
            ser.write(ch)
            buf.extend(ch)
        txt = buf[start_pos:].decode("utf-8", "replace")
        m = re.search(pattern, txt)
        if m:
            return m
    return None

def send_cmd(cmd):
    proc.stdin.write((cmd + "\n").encode("utf-8"))
    proc.stdin.flush()

def query_hover(tag):
    pos = len(buf)
    send_cmd(f"/usr/local/bin/p2_live_73_hover_query 'System Settings'; printf '\\n%s_%s\\n' {tag} DONE")
    m = pump_until(rf"{tag}_DONE", timeout_s=20.0, start_pos=pos)
    if not m:
        print(f"  [arm64-ptr-dbg] {tag}: timeout", flush=True)
        return None
    chunk = buf[pos:].decode("utf-8", "replace")
    wm = re.search(
        r"HOVER_WIN wid=(\d+) x=(-?\d+) y=(-?\d+) w=(\d+) h=(\d+) titled=(\d+) "
        r"cursor_x=(-?\d+) cursor_y=(-?\d+) hover_btn=(-?\d+) pressed_btn=(-?\d+)",
        chunk,
    )
    if not wm:
        none_m = re.search(r"HOVER_NONE[^\r\n]*", chunk)
        print(f"  [arm64-ptr-dbg] {tag}: no HOVER_WIN ({none_m.group(0) if none_m else 'empty'})", flush=True)
        return None
    return {
        "wid": int(wm.group(1)),
        "x": int(wm.group(2)),
        "y": int(wm.group(3)),
        "w": int(wm.group(4)),
        "h": int(wm.group(5)),
        "titled": int(wm.group(6)),
        "cursor_x": int(wm.group(7)),
        "cursor_y": int(wm.group(8)),
        "hover_btn": int(wm.group(9)),
        "pressed_btn": int(wm.group(10)),
    }

ptr_checks = []
def ptr_check(name, cond, detail=""):
    status = "PASS" if cond else "FAIL"
    line = f"CHECK {name}: {status}"
    if detail:
        line += f" # {detail}"
    ptr_checks.append(line)
    print(f"  [arm64-ptr] {line}", flush=True)

try:
    if not pump_until(r"login:", timeout_s=120.0, start_pos=0):
        raise RuntimeError("Timed out waiting for login:")
    pos = len(buf)
    send_cmd("root")
    pump_until(r"(root@localhost|~ #|~#|\$ )", timeout_s=15.0, start_pos=pos)
    time.sleep(1.0)

    pump_until(r"LOGINWINDOW: login screen ready", timeout_s=30.0, start_pos=0)
    unlock_pos = len(buf)
    qmp.type_text("edenpass")
    time.sleep(0.2)
    qmp.press_return()
    pump_until(r"LOGINWINDOW: desktop session ready", timeout_s=25.0, start_pos=unlock_pos)
    time.sleep(1.5)

    # Part A: Run macOS-clean AppKit apitest
    pos = len(buf)
    send_cmd("printf '===P2_LIVE_73_PROBE_%s===\\n' BEGIN; /usr/local/bin/p2_live_73_button_hover_probe; printf 'P2_LIVE_73_PROBE_RC=%d\\n' $?; printf '===P2_LIVE_73_PROBE_%s===\\n' END")
    pump_until(r"(?m)^===P2_LIVE_73_PROBE_END===\r?$", timeout_s=45.0, start_pos=pos)

    # Part B: ONE short real-pointer step over Close, Zoom, Minimize + press on System Settings
    send_cmd("'/System/Applications/System Settings.app/Contents/MacOS/System Settings' >/tmp/ss73.log 2>&1 &")
    ss0 = None
    for _ in range(25):
        time.sleep(0.5)
        ss0 = query_hover("SS_INIT")
        if ss0 and ss0["w"] >= 700:
            break

    if not ss0:
        for nm in ("ptr_ss_launched", "ptr_hover_close", "ptr_hover_zoom",
                   "ptr_hover_minimize", "ptr_press_zoom", "ptr_release_outside_clears"):
            ptr_check(nm, False, "System Settings window did not appear")
    else:
        ptr_check("ptr_ss_launched", True,
                  f"wid={ss0['wid']} rect=({ss0['x']},{ss0['y']},{ss0['w']},{ss0['h']}) titled={ss0['titled']}")
        # HarmonyMetrics 1x CSD control centers: inset=10, size=16, gap=8, tb_h=32
        if ss0["titled"]:
            close_x, mini_x, zoom_x = ss0["x"] + 16, ss0["x"] + 36, ss0["x"] + 56
            btn_y = ss0["y"] - 13
        else:
            close_x = ss0["x"] + 10 + 0 * (16 + 8) + 8
            mini_x  = ss0["x"] + 10 + 1 * (16 + 8) + 8
            zoom_x  = ss0["x"] + 10 + 2 * (16 + 8) + 8
            btn_y   = ss0["y"] + 16
        out_x = ss0["x"] + 220
        out_y = ss0["y"] + 120

        qmp.move_abs(close_x, btn_y, sw=1280.0, sh=800.0)
        time.sleep(0.35)
        st_close = query_hover("HOVER_CLOSE")
        ptr_check("ptr_hover_close",
                  bool(st_close and st_close["hover_btn"] == 1 and st_close["pressed_btn"] == 0),
                  f"pt=({close_x},{btn_y}) got={st_close}")

        qmp.move_abs(zoom_x, btn_y, sw=1280.0, sh=800.0)
        time.sleep(0.35)
        st_zoom = query_hover("HOVER_ZOOM")
        ptr_check("ptr_hover_zoom",
                  bool(st_zoom and st_zoom["hover_btn"] == 3 and st_zoom["pressed_btn"] == 0),
                  f"pt=({zoom_x},{btn_y}) got={st_zoom}")

        qmp.move_abs(mini_x, btn_y, sw=1280.0, sh=800.0)
        time.sleep(0.35)
        st_mini = query_hover("HOVER_MINI")
        ptr_check("ptr_hover_minimize",
                  bool(st_mini and st_mini["hover_btn"] == 2 and st_mini["pressed_btn"] == 0),
                  f"pt=({mini_x},{btn_y}) got={st_mini}")

        # Press on zoom button and verify pressed_btn==3 while held
        qmp.move_abs(zoom_x, btn_y, sw=1280.0, sh=800.0)
        time.sleep(0.25)
        qmp.button("left", True)
        time.sleep(0.35)
        st_press = query_hover("PRESS_ZOOM")
        ptr_check("ptr_press_zoom",
                  bool(st_press and st_press["hover_btn"] == 3 and st_press["pressed_btn"] == 3),
                  f"pt=({zoom_x},{btn_y}) got={st_press}")

        # Move off button and release so zoom cancels and both hover & pressed clear to 0
        qmp.move_abs(out_x, out_y, sw=1280.0, sh=800.0)
        time.sleep(0.25)
        qmp.button("left", False)
        time.sleep(0.35)
        st_rel = query_hover("REL_OUT")
        ptr_check("ptr_release_outside_clears",
                  bool(st_rel and st_rel["hover_btn"] == 0 and st_rel["pressed_btn"] == 0),
                  f"pt=({out_x},{out_y}) got={st_rel}")

    send_cmd("killall 'System Settings' 2>/dev/null || true; printf '\\nP2_LIVE_73_ALL_%s\\n' DONE")
    pump_until(r"P2_LIVE_73_ALL_DONE", timeout_s=10.0, start_pos=len(buf))
finally:
    try:
        qmp.quit()
    except Exception:
        pass
    try:
        qmp.close()
    except Exception:
        pass
    try:
        proc.terminate()
        proc.wait(timeout=5)
    except Exception:
        try:
            proc.kill()
        except Exception:
            pass
    ser.close()
    qerr.close()

clean = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf.decode("utf-8", "ignore")).replace("\r", "")
with open(clean_path, "w") as f:
    f.write(clean)

probe_lines = []
capture = False
for line in clean.splitlines():
    if "===P2_LIVE_73_PROBE_BEGIN===" in line:
        capture = True
        continue
    if "===P2_LIVE_73_PROBE_END===" in line:
        capture = False
        continue
    if capture and (line.startswith("CHECK ") or line.startswith("SUMMARY: ")):
        probe_lines.append(line)

with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")
for line in probe_lines:
    print(f"  [arm64] {line}")

with open(ptr_out_path, "w") as f:
    f.write("\n".join(ptr_checks) + "\n")
PYEOF

gate_assert_serial_clean "$_out/serial.clean.log"
gate_diff_compare "$HOST_OUT" "$_out/eden.probe.out" "arm64"

_ptr_fails=$(grep -c ": FAIL" "$_out/ptr.checks.out" 2>/dev/null || true)
[ "$_ptr_fails" -eq 0 ] || gate_die "[arm64] Real-pointer titlebar hover checks FAILED ($_ptr_fails failures)"

gate_info "ALL PASS (FAILS=0)"
