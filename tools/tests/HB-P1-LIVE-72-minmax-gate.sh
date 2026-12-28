#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P1-LIVE-72-minmax-gate.sh -- Host macOS oracle + headless arm64 HVF gate
# for P1-LIVE-72 (plumbing NSWindow minSize/maxSize/contentMinSize/contentMaxSize
# to SkyLightServer and enforcing them there) + P1-LIVE-61 / P2-LIVE-41 reopens.
#
# Usage:
#   sh tools/tests/HB-P1-LIVE-72-minmax-gate.sh [--arch arm64] [--host-only]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "P1-LIVE-72-minmax" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/appkit/p1_live_72_minmax_test.m"
[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

HOST_SDK=$(xcrun --sdk macosx --show-sdk-path)
[ -d "$HOST_SDK" ] || gate_die "macOS SDK not found"

mkdir -p "$GATE_OUT"
HOST_BIN="$GATE_OUT/p1_live_72_minmax_host"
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
    echo "PASS: HB-P1-LIVE-72-minmax-gate --host-only (FAILS=0)"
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
_sdk="$EDEN_SDK"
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
_probe_bin="$_out/p1_live_72_minmax_probe"
gate_info "[arm64] Cross-compiling stock-SDK apitest"
xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -O2 -Wno-deprecated-declarations -fobjc-exceptions \
    -framework AppKit -framework Foundation \
    "$PROBE_SRC" -o "$_probe_bin"
gate_verify_bin "arm64" "$_probe_bin"

# 2. Compile tiny in-guest SkyLightServer window-query helper for real-pointer step
_wq_src="$_out/p1_live_72_win_query.m"
_wq_bin="$_out/p1_live_72_win_query"
cat > "$_wq_src" << 'CEOF'
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef uint32_t (*sls_main_conn_fn)(void);
typedef int (*sls_query_wm_fn)(uint32_t cid, uint32_t *outFocusedWid, uint32_t *outWinCount,
                               uint32_t *outVisCount, uint32_t *outSwitcher, char *outActiveApp,
                               size_t appLen, char *outActiveMenu, size_t menuLen);
typedef int (*sls_get_bounds_fn)(uint32_t cid, uint32_t wid, CGRect *bounds);

int main(int argc, char **argv) {
    const char *needle = (argc > 1) ? argv[1] : "System Settings";
    void *h = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight", RTLD_LAZY);
    if (!h)
        return 1;
    sls_main_conn_fn mainConn = (sls_main_conn_fn)dlsym(h, "SLSMainConnectionID");
    sls_query_wm_fn queryWM = (sls_query_wm_fn)dlsym(h, "SLSQueryWMState");
    sls_get_bounds_fn getBounds = (sls_get_bounds_fn)dlsym(h, "SLSGetWindowBounds");
    if (!mainConn || !queryWM || !getBounds)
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
        printf("SS_WIN_NONE focused=%u app=%s\n", fwid, app);
        return 5;
    }
    CGRect r = CGRectZero;
    if (getBounds(cid, fwid, &r) != 0)
        return 4;
    printf("SS_WIN wid=%u x=%d y=%d w=%d h=%d titled=0 focused=1 app=%s\n", fwid,
           (int)r.origin.x, (int)r.origin.y, (int)r.size.width, (int)r.size.height, app);
    return 0;
}
CEOF

gate_info "[arm64] Compiling SkyLightServer window-query helper"
xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -O2 -Wno-deprecated-declarations -framework Foundation -framework CoreGraphics \
    "$_wq_src" -o "$_wq_bin"
gate_verify_bin "arm64" "$_wq_bin"

# 3. Build a temporary staging root and boot image
gate_info "[arm64] Staging binaries and building cold boot image"
gate_acquire_lock
_stage="$_out/stage-root"
rm -rf "$_stage"
cp -a "$_sys" "$_stage"
mkdir -p "$_stage/usr/local/bin"
cp -f "$_probe_bin" "$_stage/usr/local/bin/p1_live_72_minmax_probe"
cp -f "$_wq_bin" "$_stage/usr/local/bin/p1_live_72_win_query"
chmod +x "$_stage/usr/local/bin/p1_live_72_minmax_probe" "$_stage/usr/local/bin/p1_live_72_win_query"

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
gate_info "[arm64] Booting QEMU HVF for apitest + real-pointer System Settings check (slot=$BOOTSLOT)"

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

def query_ss(tag):
    pos = len(buf)
    send_cmd(f"/usr/local/bin/p1_live_72_win_query 'System Settings'; printf '\\n%s_%s\\n' {tag} DONE")
    m = pump_until(rf"{tag}_DONE", timeout_s=20.0, start_pos=pos)
    if not m:
        print(f"  [arm64-ptr-dbg] {tag}: timeout", flush=True)
        return None
    chunk = buf[pos:].decode("utf-8", "replace")
    wm = re.search(r"SS_WIN wid=(\d+) x=(-?\d+) y=(-?\d+) w=(\d+) h=(\d+) titled=(\d+) focused=(\d+)", chunk)
    if not wm:
        none_m = re.search(r"SS_WIN_NONE[^\r\n]*", chunk)
        print(f"  [arm64-ptr-dbg] {tag}: no SS_WIN ({none_m.group(0) if none_m else 'empty'})", flush=True)
        return None
    return {
        "wid": int(wm.group(1)),
        "x": int(wm.group(2)),
        "y": int(wm.group(3)),
        "w": int(wm.group(4)),
        "h": int(wm.group(5)),
        "titled": int(wm.group(6)),
        "focused": int(wm.group(7)),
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
    # Wait for login prompt
    if not pump_until(r"login:", timeout_s=120.0, start_pos=0):
        raise RuntimeError("Timed out waiting for login:")
    pos = len(buf)
    send_cmd("root")
    pump_until(r"(root@localhost|~ #|~#|\$ )", timeout_s=15.0, start_pos=pos)
    time.sleep(1.0)

    # Wait for SkyLightServer + loginwindow ready, then unlock desktop session
    pump_until(r"LOGINWINDOW: login screen ready", timeout_s=30.0, start_pos=0)
    unlock_pos = len(buf)
    qmp.type_text("edenpass")
    time.sleep(0.2)
    qmp.press_return()
    pump_until(r"LOGINWINDOW: desktop session ready", timeout_s=25.0, start_pos=unlock_pos)
    time.sleep(1.5)

    # Part A: Run macOS-clean AppKit + SkyLightServer apitest
    pos = len(buf)
    send_cmd("printf '===P1_LIVE_72_PROBE_%s===\n' BEGIN; /usr/local/bin/p1_live_72_minmax_probe; printf 'P1_LIVE_72_PROBE_RC=%d\n' $?; printf '===P1_LIVE_72_PROBE_%s===\n' END")
    pump_until(r"(?m)^===P1_LIVE_72_PROBE_END===\r?$", timeout_s=45.0, start_pos=pos)

    # Part B: ONE short real-pointer script step with real System Settings
    send_cmd("'/System/Applications/System Settings.app/Contents/MacOS/System Settings' >/tmp/ss.log 2>&1 &")
    ss0 = None
    for _ in range(25):
        time.sleep(0.5)
        ss0 = query_ss("SS_INIT")
        if ss0 and ss0["w"] >= 700:
            break

    if not ss0:
        ptr_check("ptr_ss_launched", False, "System Settings window did not appear")
        ptr_check("ptr_drag_clamped_min_w", False, "no window")
        ptr_check("ptr_drag_clamped_min_h", False, "no window")
        ptr_check("ptr_zoom_click_zoomed", False, "no window")
        ptr_check("ptr_unzoom_restores_rect", False, "no window")
    else:
        ptr_check("ptr_ss_launched", True, f"wid={ss0['wid']} rect=({ss0['x']},{ss0['y']},{ss0['w']},{ss0['h']}) titled={ss0['titled']}")

        # Drag bottom-right corner inward well below 780x540 (target ~560x400)
        br_x = ss0["x"] + ss0["w"] - 2
        br_y = ss0["y"] + ss0["h"] - 2
        dst_x = ss0["x"] + 560
        dst_y = ss0["y"] + 400
        qmp.drag(br_x, br_y, dst_x, dst_y, sw=1280.0, sh=800.0, steps=12)
        time.sleep(0.6)

        ss_drag = query_ss("SS_DRAG")
        if ss_drag:
            ptr_check("ptr_drag_clamped_min_w", ss_drag["w"] >= 778,
                      f"after_drag=({ss_drag['x']},{ss_drag['y']},{ss_drag['w']},{ss_drag['h']})")
            ptr_check("ptr_drag_clamped_min_h", ss_drag["h"] >= 538,
                      f"after_drag=({ss_drag['x']},{ss_drag['y']},{ss_drag['w']},{ss_drag['h']})")
            cur = ss_drag
        else:
            ptr_check("ptr_drag_clamped_min_w", False, "query failed after drag")
            ptr_check("ptr_drag_clamped_min_h", False, "query failed after drag")
            cur = ss0

        # Click drawn Zoom button at its HarmonyMetrics position:
        # HM_CSD_CONTROL_INSET_PT(14) + 2*(12+8) + 6 = 60pt from left, 16pt from titlebar top
        zoom_x = cur["x"] + 60
        zoom_y = (cur["y"] - 16) if cur["titled"] else (cur["y"] + 16)
        qmp.click(zoom_x, zoom_y, sw=1280.0, sh=800.0)
        time.sleep(0.8)

        ss_zoom = query_ss("SS_ZOOM")
        zoomed_ok = bool(ss_zoom and ss_zoom["w"] > cur["w"] + 80)
        ptr_check("ptr_zoom_click_zoomed", zoomed_ok,
                  f"clicked=({zoom_x},{zoom_y}) before=({cur['x']},{cur['y']},{cur['w']},{cur['h']}) after={ss_zoom}")

        # Click drawn Zoom button a second time to un-zoom (P2-LIVE-41 reopen check)
        if ss_zoom:
            zx2 = ss_zoom["x"] + 60
            zy2 = (ss_zoom["y"] - 16) if ss_zoom["titled"] else (ss_zoom["y"] + 16)
            qmp.click(zx2, zy2, sw=1280.0, sh=800.0)
            time.sleep(0.8)
            ss_unzoom = query_ss("SS_UNZOOM")
            restore_ok = bool(
                zoomed_ok and ss_unzoom and
                abs(ss_unzoom["x"] - cur["x"]) <= 4 and
                abs(ss_unzoom["y"] - cur["y"]) <= 4 and
                abs(ss_unzoom["w"] - cur["w"]) <= 4 and
                abs(ss_unzoom["h"] - cur["h"]) <= 4
            )
            ptr_check("ptr_unzoom_restores_rect", restore_ok,
                      f"expected=({cur['x']},{cur['y']},{cur['w']},{cur['h']}) got={ss_unzoom}")
        else:
            ptr_check("ptr_unzoom_restores_rect", False, "no zoomed window")

    send_cmd("killall 'System Settings' 2>/dev/null || true; echo P1_LIVE_72_ALL_DONE")
    pump_until(r"P1_LIVE_72_ALL_DONE", timeout_s=10.0, start_pos=len(buf))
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
    if "===P1_LIVE_72_PROBE_BEGIN===" in line:
        capture = True
        continue
    if "===P1_LIVE_72_PROBE_END===" in line:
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
[ "$_ptr_fails" -eq 0 ] || gate_die "[arm64] Real-pointer System Settings checks FAILED ($_ptr_fails failures)"

gate_info "ALL PASS (FAILS=0)"
