#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P2-LIVE-31-44-atlas-gate.sh -- P2-LIVE-31 (Atlas post-drag 1st click on
# Downloads sidebar row) and P2-LIVE-44 (Atlas zoomed un-zoom hitbox mismatch
# at 2x) verification gate.
#
# Usage:
#   sh tools/tests/HB-P2-LIVE-31-44-atlas-gate.sh --self-test
#   sh tools/tests/HB-P2-LIVE-31-44-atlas-gate.sh --arch arm64
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

SELF_TEST=0
PASS_ARGS=""
for arg in "$@"; do
    case "$arg" in
        --self-test)
            SELF_TEST=1
            ;;
        *)
            PASS_ARGS="$PASS_ARGS $arg"
            ;;
    esac
done

if [ "$SELF_TEST" -eq 1 ]; then
    gate_init "P2-LIVE-31-44-ATLAS" --arch both
else
    # shellcheck disable=SC2086
    gate_init "P2-LIVE-31-44-ATLAS" $PASS_ARGS
fi

UNIT_SRC="$GATE_ROOT/tools/tests/unittests/filer/p2_live31_44_atlas_geometry_test.c"
GEOM_HDR="$GATE_ROOT/CoreServices/Filer/FLWindowGeometry.h"
CTRL_SRC="$GATE_ROOT/CoreServices/Filer/FLBrowserController.m"
SIDEBAR_SRC="$GATE_ROOT/CoreServices/Filer/FLSidebarView.m"
MAIN_SRC="$GATE_ROOT/CoreServices/Filer/FilerMain.m"

# 1. Host ASan/UBSan unit test + static analysis
gate_info "Running P2-LIVE-31/44 host ASan/UBSan unit test"
gate_verify_code --asan "$UNIT_SRC"
gate_info "Running static analysis on FLWindowGeometry.h, FLBrowserController.m, FLSidebarView.m"
gate_verify_code "$GEOM_HDR" "$CTRL_SRC" "$SIDEBAR_SRC"

# 2. Source-level wiring assertions
gate_info "Checking FLWindowGeometry and post-drag sidebar wiring"
grep -q '#include "FLWindowGeometry.h"' "$CTRL_SRC" || \
    gate_die "FLBrowserController.m missing #include \"FLWindowGeometry.h\""
grep -q 'fl_standard_zoom_frame(' "$CTRL_SRC" || \
    gate_die "FLBrowserController.m missing fl_standard_zoom_frame() call"
grep -q 'fl_frame_needs_clamp(' "$CTRL_SRC" || \
    gate_die "FLBrowserController.m missing fl_frame_needs_clamp() call"
grep -q 'setFrame:clamped display:YES' "$CTRL_SRC" || \
    gate_die "FLBrowserController.m missing display:YES redraw when clamping"
grep -q 'syncLayoutAfterWindowMove' "$CTRL_SRC" || \
    gate_die "FLBrowserController.m missing syncLayoutAfterWindowMove call"
grep -q 'FL_SIDEBAR_ROW_PITCH_PT' "$SIDEBAR_SRC" || \
    gate_die "FLSidebarView.m missing FL_SIDEBAR_ROW_PITCH_PT pitch-band hit-test"
grep -q 'simulateSidebarHitTestClickForPath:' "$MAIN_SRC" || \
    gate_die "FilerMain.m missing post-drag sidebar hit-test self-test"

# 3. Binary hygiene on all requested architectures
for arch in $GATE_ARCHES; do
    gate_arch_vars "$arch"
    ATLAS_BIN="$EDEN_SYSROOT/System/Library/CoreServices/Atlas.app/Contents/MacOS/Atlas"
    [ -f "$ATLAS_BIN" ] || gate_die "Missing $arch Atlas binary: $ATLAS_BIN"
    gate_info "Verifying $arch Atlas binary hygiene"
    gate_verify_bin "$arch" "$ATLAS_BIN"
done

if [ "$SELF_TEST" -eq 1 ] || [ "$GATE_HOST_ONLY" -eq 1 ]; then
    echo "PASS: P2-LIVE-31-44-ATLAS self-test (FAILS=0)"
    exit 0
fi

# 4. Live nightly VM path (stage/boot headlessly, run Atlas --self-test over serial)
find_edk2() {
    _qbin="$1"
    _fname="$2"
    _override="${3:-}"
    if [ -n "$_override" ] && [ -r "$_override" ]; then
        printf '%s\n' "$_override"
        return 0
    fi
    _qdir=""
    [ -n "$_qbin" ] && _qdir=$(dirname -- "$_qbin")
    for _cand in \
        "${_qdir:+$_qdir/../share/qemu/$_fname}" \
        "/usr/local/share/qemu/$_fname" \
        "/usr/share/qemu/$_fname" \
        "/usr/share/edk2/aarch64/$_fname" \
        "/usr/share/edk2/ovmf/$_fname"; do
        if [ -n "$_cand" ] && [ -r "$_cand" ]; then
            printf '%s\n' "$_cand"
            return 0
        fi
    done
    return 1
}

BOOT_SLOT=""
release_bootslot() {
    if [ -n "$BOOT_SLOT" ]; then
        rm -f "$GATE_COORD/bootslot.$BOOT_SLOT/owner"
        rmdir "$GATE_COORD/bootslot.$BOOT_SLOT" 2>/dev/null || true
        BOOT_SLOT=""
    fi
}

acquire_bootslot() {
    _dl=$(( $(date +%s) + 600 ))
    while [ -z "$BOOT_SLOT" ]; do
        for _n in ${BOOT_SLOTS:-1 2 3 4 5 6 7 8}; do
            if mkdir "$GATE_COORD/bootslot.$_n" 2>/dev/null; then
                BOOT_SLOT="$_n"
                break
            fi
        done
        [ -n "$BOOT_SLOT" ] && break
        [ "$(date +%s)" -lt "$_dl" ] || gate_die "Timed out waiting for bootslot"
        sleep 2
    done
    printf '%s %s boot\n' "$GATE_ID" "$$" > "$GATE_COORD/bootslot.$BOOT_SLOT/owner"
    trap 'release_bootslot' EXIT INT TERM
}

run_qemu_selftest() {
    _arch="$1"
    _serial="$2"
    _qerr="$3"
    shift 3
    python3 -u - "$_arch" "$_serial" "$_qerr" "$@" <<'PY'
import os, re, select, subprocess, sys, time

arch, serial_path, qemu_err_path = sys.argv[1], sys.argv[2], sys.argv[3]
cmd = sys.argv[4:]
is_arm = (arch == "arm64")

serial_f = open(serial_path, "wb")
qemu_err = open(qemu_err_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=qemu_err)

sbuf = bytearray()

def pump(sec):
    end = time.monotonic() + sec
    while time.monotonic() < end:
        rem = max(0.01, min(0.1, end - time.monotonic()))
        r, _, _ = select.select([proc.stdout], [], [], rem)
        if r:
            chunk = os.read(proc.stdout.fileno(), 8192)
            if not chunk:
                break
            serial_f.write(chunk)
            serial_f.flush()
            sbuf.extend(chunk)

def wait_for(marker, deadline):
    m = marker.encode("utf-8") if isinstance(marker, str) else marker
    while time.monotonic() < deadline:
        if m in sbuf:
            return True
        if proc.poll() is not None:
            return False
        pump(0.15)
    return m in sbuf

def run_cmd(sh_cmd, tag, max_s=60):
    token = f"__DONE_{tag}__"
    pat = re.compile(rf"(?m)^{re.escape(token)}:(\d+)\r*$")
    start = len(sbuf)
    proc.stdin.write(("\x15" + sh_cmd + f"; echo {token}:$?\n").encode("utf-8"))
    proc.stdin.flush()
    dl = time.monotonic() + max_s
    while time.monotonic() < dl:
        tail_s = sbuf[start:].decode("utf-8", "replace")
        m = pat.search(tail_s)
        if m:
            return int(m.group(1)), tail_s
        if proc.poll() is not None:
            return -1, tail_s
        pump(0.15)
    return -2, sbuf[start:].decode("utf-8", "replace")

fails = 0
def check(name, cond, detail):
    global fails
    status = "PASS" if cond else "FAIL"
    if not cond:
        fails += 1
    print(f"  [{arch}] {status} {name}: {detail}")

try:
    boot_dl = time.monotonic() + (100 if is_arm else 300)
    ok = wait_for("login:", boot_dl) or wait_for("sh-", time.monotonic() + 10)
    check("BOOT_TO_SHELL", ok, "reached login/shell prompt")
    if not ok:
        raise RuntimeError("Failed to boot to login/shell")

    if b"login:" in sbuf:
        proc.stdin.write(b"root\n")
        proc.stdin.flush()
        wait_for("# ", time.monotonic() + 25)
    proc.stdin.write(b"exec /bin/sh\nexport HOME=/var/root\n")
    proc.stdin.flush()
    pump(0.5 if is_arm else 1.2)

    cmd_tmo = 45 if is_arm else 120
    desktop_dl = time.monotonic() + (35 if is_arm else 240)
    while time.monotonic() < desktop_dl:
        if b"LOGINWINDOW: desktop session ready" in sbuf or b"SYSTEMUISERVER: ready" in sbuf:
            break
        pump(0.25)

    run_cmd(
        "export HOME=/var/root; "
        "i=0; while [ $i -lt 30 ] && [ ! -f /tmp/systemuiserver.ready ]; do sleep 0.5 2>/dev/null || sleep 1; i=$((i+1)); done; "
        "ps -axo pid,comm | grep -q '[S]kyLightServer' || (/usr/local/bin/SkyLightServer >/tmp/skylight.log 2>&1 & sleep 2); "
        "rm -rf /var/root/Downloads; "
        "mkdir -p /var/root/Desktop /var/root/Documents /var/root/.Trash; "
        "sleep 1",
        "wait_desktop_ready", cmd_tmo)

    selftest_tmo = 90 if is_arm else 360
    rc_st, st_out = run_cmd(
        "export HOME=/var/root; "
        "if [ -x /System/Library/CoreServices/Atlas.app/Contents/MacOS/Atlas ]; then "
        "  ATLAS_BIN=/System/Library/CoreServices/Atlas.app/Contents/MacOS/Atlas; "
        "else "
        "  ATLAS_BIN=/System/Library/CoreServices/Filer.app/Contents/MacOS/Filer; "
        "fi; "
        "HOME=/var/root \"$ATLAS_BIN\" --self-test 2>/tmp/atlas-selftest.err",
        "atlas_selftest", selftest_tmo)

    check("ATLAS_SELFTEST_RC", rc_st == 0, f"rc={rc_st}")
    for marker in (
        "FILER_SELFTEST_RESULT=PASS FAILS=0",
        "FILER_SELFTEST_ZOOM_WORKAREA=PASS",
        "FILER_SELFTEST_ZOOM_REPAINT=PASS",
        "FILER_SELFTEST_POST_DRAG_SIDEBAR_NAV=PASS",
    ):
        check(marker.split("=")[0], marker in st_out, f"{marker} in selftest output")

    rc_cr, crash_out = run_cmd(
        "N=$(find /Library/Logs/DiagnosticReports -maxdepth 1 \\( -name '*.crash' -o -name '*.ips' \\) 2>/dev/null "
        "| grep -E 'Atlas|Filer' | wc -l | tr -d ' '); "
        "printf '\\nATLAS_CRASH_COUNT=%s\\n' \"$N\"; "
        "if [ \"$N\" != 0 ]; then "
        "  find /Library/Logs/DiagnosticReports -maxdepth 1 \\( -name '*.crash' -o -name '*.ips' \\) 2>/dev/null "
        "  | grep -E 'Atlas|Filer' | while read -r f; do echo === CRASH \"$f\" ===; head -n 40 \"$f\"; done; "
        "fi",
        "atlas_crashes", cmd_tmo)
    m_cr = re.search(r"ATLAS_CRASH_COUNT=(\d+)", crash_out)
    crash_n = int(m_cr.group(1)) if m_cr else -1
    check("ZERO_ATLAS_CRASHES", rc_cr == 0 and crash_n == 0, f"rc={rc_cr} crash_count={crash_n}")
finally:
    proc.terminate()
    try:
        proc.wait(timeout=10)
    except subprocess.TimeoutExpired:
        proc.kill()
    serial_f.close()
    qemu_err.close()

sys.exit(0 if fails == 0 else 1)
PY
}

ARCH=""
for arch in $GATE_ARCHES; do
    ARCH="$arch"
    break
done
[ -n "$ARCH" ] || gate_die "No target architecture selected"
gate_arch_vars "$ARCH"

RUN_DIR="$GATE_OUT/$ARCH"
mkdir -p "$RUN_DIR"
SERIAL="$RUN_DIR/serial-${ARCH}.log"
QEMU_ERR="$RUN_DIR/qemu-${ARCH}.err"
MKIMAGE_LOG="$RUN_DIR/mkimage-${ARCH}.log"
IMG_BASE="$RUN_DIR/p2-live31-44-atlas.img"
rm -f "$SERIAL" "$QEMU_ERR" "$MKIMAGE_LOG"

if [ "$ARCH" = "arm64" ]; then
    QEMU_BIN=$(command -v qemu-system-aarch64 2>/dev/null || true)
    [ -n "$QEMU_BIN" ] || gate_die "qemu-system-aarch64 not found in PATH"
    FW_PATH=$(find_edk2 "$QEMU_BIN" edk2-aarch64-code.fd "${LADDER_FW:-}" || true)
    [ -n "$FW_PATH" ] || gate_die "edk2-aarch64-code.fd not found"
    MKIMAGE_ARCH="arm64"
else
    QEMU_BIN=$(command -v qemu-system-x86_64 2>/dev/null || true)
    [ -n "$QEMU_BIN" ] || gate_die "qemu-system-x86_64 not found in PATH"
    FW_PATH=$(find_edk2 "$QEMU_BIN" edk2-x86_64-code.fd "${OVMF_CODE:-}" || true)
    [ -n "$FW_PATH" ] || gate_die "edk2-x86_64-code.fd not found"
    MKIMAGE_ARCH="x86_64"
fi

gate_info "Staging $ARCH disk image for in-guest Atlas --self-test"
gate_acquire_lock
if ! sh "$GATE_ROOT/tools/mkimage.sh" --arch "$MKIMAGE_ARCH" --format real \
    --root "$EDEN_SYSROOT" --boot-args "serial=3 eden.autologin=1" \
    -o "$IMG_BASE" --verify > "$MKIMAGE_LOG" 2>&1; then
    tail -n 25 "$MKIMAGE_LOG" >&2 || true
    gate_release_lock
    gate_die "mkimage failed for $ARCH (see $MKIMAGE_LOG)"
fi
gate_release_lock

gate_info "Booting $ARCH headlessly and running Atlas --self-test over serial"
acquire_bootslot
PY_RC=0
if [ "$ARCH" = "arm64" ]; then
    run_qemu_selftest "$ARCH" "$SERIAL" "$QEMU_ERR" \
        "$QEMU_BIN" -M virt,gic-version=3,highmem=on -accel hvf -cpu host \
        -m 2G -smp 2 -bios "$FW_PATH" \
        -device virtio-gpu-pci,xres=2560,yres=1600 \
        -device virtio-keyboard-pci,id=vkbd \
        -device virtio-rng-device \
        -drive "if=none,id=esp,format=raw,file=${IMG_BASE}.esp.img" \
        -device virtio-blk-device,drive=esp \
        -device ahci,id=ahci0 \
        -drive "if=none,id=root,format=raw,file=${IMG_BASE}.hfs.img" \
        -device ide-hd,drive=root,bus=ahci0.0 \
        -snapshot -display none -monitor none -no-reboot -serial stdio || PY_RC=$?
else
    run_qemu_selftest "$ARCH" "$SERIAL" "$QEMU_ERR" \
        "$QEMU_BIN" -M q35 -cpu Penryn -m 2G -accel tcg \
        -vga none -device VGA,xres=1280,yres=800 \
        -device virtio-rng-pci \
        -device virtio-keyboard-pci,id=vkbd \
        -device virtio-tablet-pci,id=vtab \
        -device virtio-mouse-pci,id=vmouse \
        -drive "file=${IMG_BASE}.esp.img,format=raw,file.locking=off" \
        -drive "file=${IMG_BASE}.hfs.img,format=raw,file.locking=off" \
        -drive "if=pflash,format=raw,readonly=on,file=$FW_PATH" \
        -snapshot -display none -monitor none -no-reboot -no-shutdown -serial stdio || PY_RC=$?
fi
release_bootslot
trap - EXIT INT TERM

[ "$PY_RC" -eq 0 ] || gate_die "In-guest Atlas --self-test failed on $ARCH (rc=$PY_RC, see $SERIAL)"
gate_assert_serial_clean "$SERIAL"
echo "PASS: P2-LIVE-31-44-ATLAS ($ARCH in-guest Atlas --self-test verified, FAILS=0)"
