#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P1-LIVE-60-classic-gate.sh -- Host macOS oracle + headless arm64 HVF
# differential + real-program Modern<->Classic Theme Family toggle gate for P1-LIVE-60.
#
# Usage:
#   sh tools/tests/HB-P1-LIVE-60-classic-gate.sh [--arch arm64] [--host-only]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "P1-LIVE-60-classic" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/appkit/p1_live_60_classic_test.m"
[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

HOST_SDK=$(xcrun --sdk macosx --show-sdk-path)
[ -d "$HOST_SDK" ] || gate_die "macOS SDK not found"

mkdir -p "$GATE_OUT"
HOST_BIN="$GATE_OUT/p1_live_60_classic_host"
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
    echo "PASS: HB-P1-LIVE-60-classic-gate --host-only (FAILS=0)"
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

gate_info "[arm64] Verifying AppKit + Onyx2D binary hygiene"
gate_verify_bin "arm64" "$_sys/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
if [ -f "$_sys/System/Library/Frameworks/Onyx2D.framework/Versions/A/Onyx2D" ]; then
    gate_verify_bin "arm64" "$_sys/System/Library/Frameworks/Onyx2D.framework/Versions/A/Onyx2D"
fi

# 1. Cross-compile stock-SDK apitest for arm64
_probe_bin="$_out/p1_live_60_classic_probe"
gate_info "[arm64] Cross-compiling stock-SDK apitest"
xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -O2 -Wno-deprecated-declarations -fobjc-exceptions \
    -framework AppKit -framework Foundation \
    "$PROBE_SRC" -o "$_probe_bin"
gate_verify_bin "arm64" "$_probe_bin"

# 2. Compile tiny in-guest SkyLightServer window-rect query helper
_wq_src="$_out/p1_live_60_win_query.m"
_wq_bin="$_out/p1_live_60_win_query"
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
    uint8_t extra_pad[64];
    mach_msg_trailer_t trailer;
} win_state_rep_t;

int main(int argc, char **argv) {
    const char *needle = (argc > 1) ? argv[1] : "System Settings";
    if (strcmp(needle, "--prefs") == 0) {
        CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                                 kCFPreferencesAnyHost);
        CFPreferencesSynchronize(CFSTR("org.edenos.Harmony"), kCFPreferencesCurrentUser,
                                 kCFPreferencesAnyHost);
        CFPropertyListRef tf = CFPreferencesCopyValue(CFSTR("ThemeFamily"),
                                                      CFSTR("org.edenos.Harmony"),
                                                      kCFPreferencesCurrentUser,
                                                      kCFPreferencesAnyHost);
        CFPropertyListRef as = CFPreferencesCopyValue(CFSTR("AppleInterfaceStyle"),
                                                      kCFPreferencesAnyApplication,
                                                      kCFPreferencesCurrentUser,
                                                      kCFPreferencesAnyHost);
        char tfbuf[64] = "UNSET", asbuf[64] = "Light";
        if (tf && CFGetTypeID(tf) == CFStringGetTypeID())
            CFStringGetCString((CFStringRef)tf, tfbuf, sizeof(tfbuf), kCFStringEncodingUTF8);
        if (as && CFGetTypeID(as) == CFStringGetTypeID())
            CFStringGetCString((CFStringRef)as, asbuf, sizeof(asbuf), kCFStringEncodingUTF8);
        if (tf) CFRelease(tf);
        if (as) CFRelease(as);
        printf("PREFS tf=%s as=%s\n", tfbuf, asbuf);
        return 0;
    }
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
        printf("WIN_NONE focused=%u app=%s\n", fwid, app);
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

    printf("WIN_RECT wid=%u x=%d y=%d w=%d h=%d titled=%u app=%s cursor=%d,%d btn=%u seq=%u\n",
           rep.wid, rep.x, rep.y, rep.w, rep.h, rep.titled, app, rep.cursor_x, rep.cursor_y,
           rep.cursor_btn, rep.event_seq);
    return 0;
}
CEOF

gate_info "[arm64] Compiling SkyLightServer window-query helper"
xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -O2 -Wno-deprecated-declarations -framework Foundation \
    "$_wq_src" -o "$_wq_bin"
gate_verify_bin "arm64" "$_wq_bin"

# 3. Stage binaries and build cold two-drive boot image (ESP + HFS+ root)
gate_info "[arm64] Staging binaries and building cold boot image"
gate_acquire_lock
mkdir -p "$_sys/usr/local/bin"
cp -f "$_probe_bin" "$_sys/usr/local/bin/p1_live_60_classic_probe"
cp -f "$_wq_bin" "$_sys/usr/local/bin/p1_live_60_win_query"
chmod +x "$_sys/usr/local/bin/p1_live_60_classic_probe" \
         "$_sys/usr/local/bin/p1_live_60_win_query"

_free_kb=$(df -k "$_out" 2>/dev/null | awk 'NR==2 {print $4}')
if [ "${_free_kb:-0}" -ge 15728640 ]; then
    sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real --no-checksum \
        --root "$_sys" --boot-args "serial=3" \
        -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1 || {
        tail -n 40 "$_out/mkimage.log" >&2
        gate_release_lock
        gate_die "[arm64] mkimage.sh failed"
    }
else
    gate_info "[arm64] Using mkimage.sh --low-disk-sidecars (free=${_free_kb}KiB)"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real --low-disk-sidecars \
        --hfs-free-mb 64 --no-checksum --root "$_sys" --boot-args "serial=3" \
        -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1 || {
        tail -n 40 "$_out/mkimage.log" >&2
        gate_release_lock
        gate_die "[arm64] mkimage.sh --low-disk-sidecars failed"
    }
fi
gate_release_lock

trap cleanup_gate INT TERM EXIT

acquire_bootslot
gate_info "[arm64] Booting QEMU HVF for apitest + real built-in apps 20x family/darklight before/after resize (slot=$BOOTSLOT)"

python3 - "$_out" "$_qbin" "$_edk2" "$GATE_ROOT" << 'PYEOF'
import json, os, re, select, subprocess, sys, time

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

def run_guest_cmd(cmd, tag, timeout_s=20.0):
    pos = len(buf)
    send_cmd(f"{cmd}; printf '\\n%s_%s\\n' {tag} DONE")
    pump_until(rf"{tag}_DONE", timeout_s=timeout_s, start_pos=pos)
    raw = buf[pos:].decode("utf-8", "replace")
    return re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw).replace("\r", "")

def query_win(app_name, tag):
    chunk = run_guest_cmd(f"/usr/local/bin/p1_live_60_win_query '{app_name}'", tag)
    wm = re.search(
        r"WIN_RECT wid=(\d+) x=(-?\d+) y=(-?\d+) w=(\d+) h=(\d+) titled=(\d+)",
        chunk,
    )
    if not wm:
        return None
    return {
        "wid": int(wm.group(1)),
        "x": int(wm.group(2)),
        "y": int(wm.group(3)),
        "w": int(wm.group(4)),
        "h": int(wm.group(5)),
        "titled": int(wm.group(6)),
    }

ptr_checks = []
def ptr_check(name, cond, detail=""):
    status = "PASS" if cond else "FAIL"
    line = f"CHECK {name}: {status}"
    if detail:
        line += f" # {detail}"
    ptr_checks.append(line)
    print(f"  [arm64-real] {line}", flush=True)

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
    send_cmd("printf '===P1_LIVE_60_PROBE_%s===\\n' BEGIN; /usr/local/bin/p1_live_60_classic_probe; printf 'P1_LIVE_60_PROBE_RC=%d\\n' $?; printf '===P1_LIVE_60_PROBE_%s===\\n' END")
    pump_until(r"(?m)^===P1_LIVE_60_PROBE_END===\r?$", timeout_s=45.0, start_pos=pos)

    # Clear any pre-existing crash logs before real-program test
    run_guest_cmd("rm -f /Library/Logs/DiagnosticReports/*.ips /Library/Logs/DiagnosticReports/*.crash 2>/dev/null || true", "CLR_CRASH")

    # Part B: Open every built-in app, then System Settings on Appearance.
    # Launch the other built-ins first so System Settings opens frontmost.
    atlas_chk = run_guest_cmd(
        "if [ -x '/System/Library/CoreServices/Atlas.app/Contents/MacOS/Atlas' ]; then "
        "'/System/Library/CoreServices/Atlas.app/Contents/MacOS/Atlas' >/tmp/atlas60.log 2>&1 & "
        "echo ATLAS_PID=$!; "
        "elif [ -x '/System/Library/CoreServices/Filer.app/Contents/MacOS/Filer' ]; then "
        "'/System/Library/CoreServices/Filer.app/Contents/MacOS/Filer' >/tmp/atlas60.log 2>&1 & "
        "echo ATLAS_PID=$!; "
        "else echo ATLAS_PID=0; fi",
        "LAUNCH_ATLAS"
    )
    am = re.search(r"ATLAS_PID=(\d+)", atlas_chk)
    atlas_pid = int(am.group(1)) if am else 0
    time.sleep(1.2)

    pulse_chk = run_guest_cmd(
        "'/System/Applications/Pulse.app/Contents/MacOS/Pulse' >/tmp/pulse60.log 2>&1 & "
        "echo PULSE_PID=$!",
        "LAUNCH_PULSE"
    )
    pm = re.search(r"PULSE_PID=(\d+)", pulse_chk)
    pulse_pid = int(pm.group(1)) if pm else 0
    time.sleep(1.2)

    beacon_chk = run_guest_cmd(
        "'/System/Applications/Beacon.app/Contents/MacOS/Beacon' >/tmp/beacon60.log 2>&1 & "
        "echo BEACON_PID=$!",
        "LAUNCH_BEACON"
    )
    bm = re.search(r"BEACON_PID=(\d+)", beacon_chk)
    beacon_pid = int(bm.group(1)) if bm else 0
    time.sleep(1.2)

    ss_chk = run_guest_cmd(
        "'/System/Applications/System Settings.app/Contents/MacOS/System Settings' --pane appearance >/tmp/ss60.log 2>&1 & echo SS_PID=$!",
        "LAUNCH_SS"
    )
    sm = re.search(r"SS_PID=(\d+)", ss_chk)
    ss_pid = int(sm.group(1)) if sm else 0

    ss0 = None
    for _ in range(25):
        time.sleep(0.5)
        ss0 = query_win("System Settings", "SS_INIT")
        if ss0 and ss0["w"] >= 600:
            break

    def parse_dock_layout():
        txt = buf.decode("utf-8", "replace")
        ms = list(re.finditer(r"DOCK-LAYOUT\s+(\{[^\r\n]*\})", txt))
        for m in reversed(ms):
            try:
                data = json.loads(m.group(1))
                return data
            except Exception:
                pass
        return None

    def dock_point(app_name):
        lay = parse_dock_layout()
        if not lay:
            return None
        for t in lay.get("tiles", []):
            if str(t.get("name", "")).lower() == app_name.lower():
                return float(t.get("cx", 0.0)), float(lay.get("tile_cy", 0.0))
        return None

    def raise_app_via_dock(app_name, tag):
        pt = dock_point(app_name)
        if not pt:
            return False
        qmp.move_abs(pt[0], pt[1], sw=1280.0, sh=800.0)
        time.sleep(0.15)
        qmp.button("left", True)
        time.sleep(0.08)
        qmp.button("left", False)
        time.sleep(0.45)
        return True

    def read_state(tag):
        st = run_guest_cmd(
            "/usr/local/bin/p1_live_60_win_query --prefs; "
            f"for p in {atlas_pid} {ss_pid} {pulse_pid} {beacon_pid}; do "
            "  kill -0 $p 2>/dev/null || echo DEAD=$p; done",
            tag,
            timeout_s=12.0,
        )
        tfm = re.search(r"PREFS tf=(Classic|Modern|UNSET) as=(Dark|Light)\b", st)
        dead = re.findall(r"DEAD=(\d+)", st)
        return (tfm.group(1) if tfm else "?", tfm.group(2) if tfm else "?",
                not dead, dead)

    def click_control(tx, ty):
        qmp.move_abs(tx, ty, sw=1280.0, sh=800.0)
        time.sleep(0.12)
        qmp.button("left", True)
        time.sleep(0.09)
        qmp.button("left", False)
        time.sleep(0.75)

    apps_ok = (
        atlas_pid > 0 and pulse_pid > 0 and beacon_pid > 0 and ss_pid > 0 and ss0 is not None
    )
    ptr_check("real_builtin_apps_open", apps_ok,
              f"atlas_pid={atlas_pid} pulse_pid={pulse_pid} beacon_pid={beacon_pid} "
              f"ss_pid={ss_pid} ss0={ss0}")

    if not ss0 or ss_pid == 0 or atlas_pid == 0:
        ptr_check("real_toggle_20x_before_alive", False, "built-in apps did not launch")
        ptr_check("real_toggle_20x_after_resize_alive", False, "built-in apps did not launch")
        ptr_check("real_zero_crashes", False, "built-in apps did not launch")
    else:
        # Coordinates are relative to the top-left of the System Settings frame
        # (validated against the current Appearance pane layout).
        ssx, ssy = float(ss0["x"]), float(ss0["y"])
        coords = {
            "Modern": (ssx + 467.0, ssy + 299.0),
            "Classic": (ssx + 557.0, ssy + 299.0),
            "Light": (ssx + 448.0, ssy + 198.0),
            "Dark": (ssx + 553.0, ssy + 198.0),
            "Blur": (ssx + 581.0, ssy + 477.0),
        }
        print(f"  [arm64-real] Settings frame=({ss0['x']},{ss0['y']},{ss0['w']},{ss0['h']}) "
              f"coords={coords}", flush=True)

        def run_phase(phase, cycles=20):
            ok_steps = 0
            alive_all = True
            saw_tf = set()
            saw_as = set()
            # Ensure no other window covers System Settings controls.
            raise_app_via_dock("System Settings", f"{phase}_RAISE")
            time.sleep(0.4)
            for i in range(cycles):
                want_classic = (i % 2 == 0)
                target = "Classic" if want_classic else "Modern"
                tx, ty = coords[target]
                got = False
                for attempt in range(2):
                    click_control(tx, ty)
                    tf, as_, alive, dead = read_state(f"{phase}_FAM_{i}_{attempt}")
                    saw_tf.add(tf)
                    if not alive:
                        alive_all = False
                        print(f"  [arm64-real] {phase} family {i+1}/20 DEAD {dead}", flush=True)
                    if tf == target:
                        got = True
                        break
                    time.sleep(0.35)
                print(f"  [arm64-real] {phase} family {i+1}/{cycles} target={target} "
                      f"tf={tf} ok={got} alive={alive_all}", flush=True)
                if got and alive_all:
                    ok_steps += 1
                else:
                    alive_all = alive_all and alive
                    break
            fam_ok = ok_steps == cycles and alive_all and "Classic" in saw_tf and "Modern" in saw_tf

            dark_ok_steps = 0
            dark_alive = True
            for i in range(cycles):
                want_dark = (i % 2 == 0)
                target = "Dark" if want_dark else "Light"
                tx, ty = coords[target]
                got = False
                for attempt in range(2):
                    click_control(tx, ty)
                    tf, as_, alive, dead = read_state(f"{phase}_DARK_{i}_{attempt}")
                    saw_as.add("Dark" if as_.lower() == "dark" else "Light")
                    if not alive:
                        dark_alive = False
                        print(f"  [arm64-real] {phase} appearance {i+1}/20 DEAD {dead}", flush=True)
                    got_as = (as_.lower() == "dark") if want_dark else (as_.lower() != "dark")
                    if got_as:
                        got = True
                        break
                    time.sleep(0.35)
                print(f"  [arm64-real] {phase} appearance {i+1}/{cycles} target={target} "
                      f"as={as_} ok={got} alive={dark_alive}", flush=True)
                if got and dark_alive:
                    dark_ok_steps += 1
                else:
                    dark_alive = dark_alive and alive
                    break
            dark_ok = dark_ok_steps == cycles and dark_alive and "Dark" in saw_as and "Light" in saw_as
            return fam_ok and dark_ok, fam_ok, dark_ok, ok_steps, dark_ok_steps

        before_ok, bfam, bdark, bfam_n, bdark_n = run_phase("before")
        ptr_check("real_toggle_20x_before_alive", before_ok,
                  f"family={bfam_n}/20 darklight={bdark_n}/20 apps=Atlas+Pulse+Beacon+Settings")

        # Resize Atlas between the two stress phases.
        raise_app_via_dock("Atlas", "RESIZE_RAISE")
        time.sleep(0.4)
        at0 = query_win("Atlas", "ATLAS_PRE_RESIZE")
        resized_ok = False
        at1 = at0
        if at0 and at0["w"] > 0:
            rx = float(at0["x"] + at0["w"] - 2)
            ry = float(at0["y"] + at0["h"] / 2)
            qmp.move_abs(rx, ry, sw=1280.0, sh=800.0)
            time.sleep(0.15)
            qmp.button("left", True)
            time.sleep(0.1)
            for i in range(1, 11):
                qmp.move_abs(rx + i * 9.0, ry, sw=1280.0, sh=800.0)
                time.sleep(0.025)
            qmp.button("left", False)
            time.sleep(0.5)
            at1 = query_win("Atlas", "ATLAS_POST_RESIZE")
            resized_ok = bool(at1 and at1["w"] >= at0["w"] + 40)
        ptr_check("real_atlas_resized", resized_ok, f"before={at0} after={at1}")

        after_ok, afam, adark, afam_n, adark_n = run_phase("after")
        ptr_check("real_toggle_20x_after_resize_alive", after_ok,
                  f"family={afam_n}/20 darklight={adark_n}/20 apps=Atlas+Pulse+Beacon+Settings")

        # Inspect DiagnosticReports for any crashes / .ips
        crash_out = run_guest_cmd(
            "FILES=$(find /Library/Logs/DiagnosticReports -maxdepth 1 \\( -name '*.ips' -o -name '*.crash' \\) 2>/dev/null); "
            "CNT=$(printf '%s\\n' \"$FILES\" | grep -c . || true); "
            "echo CRASH_COUNT=$CNT; "
            "for f in $FILES; do "
            "  [ -f \"$f\" ] || continue; "
            "  echo \"=== CRASH_REPORT: $f ===\"; "
            "  cat \"$f\"; "
            "done; "
            "echo '=== SS_LOG ==='; tail -n 30 /tmp/ss60.log 2>/dev/null || true; "
            "echo '=== ATLAS_LOG ==='; tail -n 30 /tmp/atlas60.log 2>/dev/null || true; "
            "echo '=== PULSE_LOG ==='; tail -n 30 /tmp/pulse60.log 2>/dev/null || true; "
            "echo '=== BEACON_LOG ==='; tail -n 30 /tmp/beacon60.log 2>/dev/null || true",
            "CRASH_CHK",
            timeout_s=30.0,
        )
        cm = re.search(r"(?m)^CRASH_COUNT=(\d+)", crash_out)
        crash_cnt = int(cm.group(1)) if cm else 0
        if crash_cnt > 0 or not after_ok or not before_ok:
            print(crash_out, flush=True)
        ptr_check("real_zero_crashes", crash_cnt == 0, f"crash_reports={crash_cnt}")

    run_guest_cmd("killall 'System Settings' Atlas Filer 2>/dev/null || true", "CLEANUP_APPS")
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
    if "===P1_LIVE_60_PROBE_BEGIN===" in line:
        capture = True
        continue
    if "===P1_LIVE_60_PROBE_END===" in line:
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
[ "$_ptr_fails" -eq 0 ] || gate_die "[arm64] Real-program Classic<->Modern toggle checks FAILED ($_ptr_fails failures)"

gate_info "ALL PASS (FAILS=0)"
