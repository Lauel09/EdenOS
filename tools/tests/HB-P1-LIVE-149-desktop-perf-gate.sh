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
#include <dlfcn.h>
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

int main(int argc, char **argv) {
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
    mach_port_t srv = MACH_PORT_NULL;
    if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &srv) != KERN_SUCCESS ||
        srv == MACH_PORT_NULL) return 6;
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
    -Wno-deprecated-declarations -framework Foundation "$_wq_src" -o "$_wq_bin"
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
    qmp.type_text("eden"); time.sleep(0.2); qmp.press_return()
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
        zx, zy = at0["x"] / SCALE + 66.0, at0["y"] / SCALE + 14.0
        reset_scenario("atlas_zoom")
        click(zx, zy); time.sleep(0.6)
        atz = query_win("Atlas", "ATLAS_ZOOMED")
        qmp.move_abs(*PARK, sw=W, sh=H); time.sleep(0.25)
        qmp.screendump(str(out / "shots" / "atlas_zoomed.png"))
        if atz:
            uzx, uzy = atz["x"] / SCALE + 66.0, atz["y"] / SCALE + 14.0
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
finally:
    try: run_guest_cmd("killall 'System Settings' Atlas 2>/dev/null || true", "CLEANUP", timeout_s=8.0)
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
