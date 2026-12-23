#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P2-LIVE-49-launcher-gate.sh -- Nightly arm64 launcher gate (P2-LIVE-46 + P2-LIVE-49).
#
# Runs tools/qemu/eden-desktop.sh with default options (real Cocoa window + coreaudio when a
# logged-in host GUI session is present) and verifies:
#   1. Unscaled Cocoa window default when guest fits host screen (and explicit --zoom-to-fit).
#   2. Window/cursor probe catches broken zoom-to-fit=on distortion and verifies cursor ratio ~1.000.
#   3. Active mouse reported by QMP query-mice is absolute (virtio-tablet, not relative).
#   4. Zero kernel panics or crash markers in serial output.
#
# When no logged-in host GUI session is present (e.g. headless CI/sandbox), the Cocoa window
# check skips visibly while still verifying the host probe, --dry-run matrix, QMP query-mice,
# and zero-panic arm64 HVF boot.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "P2-LIVE-49-launcher" "$@"

[ "$GATE_ARCHES" = "arm64" ] || gate_die "live launcher gate runs on --arch arm64 only (got: $GATE_ARCHES)"

LAUNCHER="$GATE_ROOT/tools/qemu/eden-desktop.sh"
PROBE_SRC="$GATE_ROOT/tools/tests/unittests/desktop/p2_live49_window_cursor_probe.m"
[ -f "$LAUNCHER" ] || gate_die "missing launcher: $LAUNCHER"
[ -f "$PROBE_SRC" ] || gate_die "missing probe source: $PROBE_SRC"

TMP_RUN=$(mktemp -d "${TMPDIR:-/tmp}/eden-p2-live-49.XXXXXX")
SLOT=""
QEMU_PID=""

cleanup() {
    _rc=$?
    if [ -n "$QEMU_PID" ] && kill -0 "$QEMU_PID" 2>/dev/null; then
        kill -TERM "$QEMU_PID" 2>/dev/null || true
        _w=0
        while [ "$_w" -lt 20 ] && kill -0 "$QEMU_PID" 2>/dev/null; do
            sleep 0.2
            _w=$((_w + 1))
        done
        kill -KILL "$QEMU_PID" 2>/dev/null || true
        wait "$QEMU_PID" 2>/dev/null || true
    fi
    [ -z "$SLOT" ] || rm -rf "${GATE_COORD:?}/bootslot.${SLOT:?}"
    rm -rf "${TMP_RUN:?}"
    exit "$_rc"
}
trap cleanup EXIT INT TERM HUP

# --------------------------------------------------------------------------
# Step 1: Compile host probe dylib + CLI checker and prove broken-case catch
# --------------------------------------------------------------------------
gate_info "Step 1: Compile host window/cursor probe & run broken-case self-test"
PROBE_DYLIB="$TMP_RUN/libp2_live49_probe.dylib"
PROBE_TOOL="$TMP_RUN/p2_live49_probe_tool"
HOST_CLANG=$(command -v clang || echo /usr/bin/clang)

"$HOST_CLANG" -O2 -Wall -Wextra -fobjc-arc -shared \
    -framework Cocoa -framework QuartzCore \
    -o "$PROBE_DYLIB" "$PROBE_SRC" || gate_die "failed to compile probe dylib"

"$HOST_CLANG" -O2 -Wall -Wextra -fobjc-arc -DEDEN_PROBE_MAIN \
    -framework Cocoa -framework QuartzCore \
    -o "$PROBE_TOOL" "$PROBE_SRC" || gate_die "failed to compile probe tool"

"$PROBE_TOOL" --self-test || gate_die "probe self-test failed"
echo "CHECK host-probe-compile-and-selftest: PASS"

# --------------------------------------------------------------------------
# Step 2: Verify launcher dry-run (default unscaled vs explicit --zoom-to-fit)
# --------------------------------------------------------------------------
gate_info "Step 2: Verify eden-desktop.sh dry-run Cocoa display flags"
DRY_DEFAULT=$(EDEN_HOST_FITS_UNSCALED=1 sh "$LAUNCHER" --arch arm64 --dry-run)
printf '%s\n' "$DRY_DEFAULT" | grep -q -- '-display cocoa' || gate_die "default dry-run missing -display cocoa"
if printf '%s\n' "$DRY_DEFAULT" | grep -q -- 'zoom-to-fit=on'; then
    gate_die "default dry-run unexpectedly enabled zoom-to-fit=on when host fits"
fi
echo "CHECK dry-run-default-unscaled: PASS"

DRY_ZOOM=$(EDEN_HOST_FITS_UNSCALED=1 sh "$LAUNCHER" --arch arm64 --zoom-to-fit --dry-run)
printf '%s\n' "$DRY_ZOOM" | grep -q -- '-display cocoa,zoom-to-fit=on' || gate_die "--zoom-to-fit dry-run missing zoom-to-fit=on"
echo "CHECK dry-run-explicit-zoom-to-fit: PASS"

DRY_SMALL=$(EDEN_HOST_FITS_UNSCALED=0 sh "$LAUNCHER" --arch arm64 --dry-run)
printf '%s\n' "$DRY_SMALL" | grep -q -- '-display cocoa,zoom-to-fit=on' || gate_die "small-host dry-run missing zoom-to-fit=on fallback"
echo "CHECK dry-run-small-host-fallback: PASS"

# --------------------------------------------------------------------------
# Step 3: Acquire boot slot and launch arm64 HVF VM
# --------------------------------------------------------------------------
HAS_GUI=0
GUI_STATUS=$("$PROBE_TOOL" --check-gui 2>&1) && HAS_GUI=1 || HAS_GUI=0
gate_info "Step 3: Host GUI session check -> $GUI_STATUS"

_tries=0
while [ -z "$SLOT" ]; do
    for _i in ${BOOT_SLOTS:-1 2}; do
        if mkdir "$GATE_COORD/bootslot.$_i" 2>/dev/null; then
            SLOT="$_i"
            break
        fi
    done
    [ -n "$SLOT" ] || {
        _tries=$((_tries + 1))
        [ "$_tries" -lt 300 ] || gate_die "timed out waiting for boot slot"
        sleep 2
    }
done
printf 'P2-LIVE-49 %s boot\n' "$$" > "$GATE_COORD/bootslot.$SLOT/owner"

QMP_PIPE="$TMP_RUN/qmp"
mkfifo "${QMP_PIPE}.in" "${QMP_PIPE}.out"
SERIAL_LOG="$TMP_RUN/serial.log"
QEMU_LOG="$TMP_RUN/qemu.log"
PROBE_LOG="$TMP_RUN/window-cursor.log"
IMG_DIR="${EDEN_P2_LIVE_49_IMG_DIR:-/tmp/eden-desktop-live/arm64}"

if [ "$HAS_GUI" -eq 1 ]; then
    gate_info "Launching eden-desktop.sh (real Cocoa window + coreaudio + cursor probe)"
    EDEN_WINDOW_CURSOR_PROBE_LOG="$PROBE_LOG" \
    DYLD_INSERT_LIBRARIES="$PROBE_DYLIB" \
    sh "$LAUNCHER" --arch arm64 --autologin --reuse-img --img-dir "$IMG_DIR" \
        --qmp "pipe:$QMP_PIPE" --serial-log "$SERIAL_LOG" > "$QEMU_LOG" 2>&1 </dev/null &
    QEMU_PID=$!
else
    echo "CHECK cocoa-window-cursor: SKIP (no logged-in host GUI session: $GUI_STATUS)"
    gate_info "Launching eden-desktop.sh --headless to verify query-mice & zero panics on arm64 HVF"
    sh "$LAUNCHER" --arch arm64 --autologin --headless --reuse-img --img-dir "$IMG_DIR" \
        --qmp "pipe:$QMP_PIPE" --serial-log "$SERIAL_LOG" > "$QEMU_LOG" 2>&1 </dev/null &
    QEMU_PID=$!
fi

# --------------------------------------------------------------------------
# Step 4: Verify QMP query-mice (active mouse is absolute) + boot stability
# --------------------------------------------------------------------------
gate_info "Step 4: Querying QMP query-mice and waiting for boot stability"
if ! python3 - "$QMP_PIPE" "$QEMU_PID" "$SERIAL_LOG" "$HAS_GUI" "$PROBE_LOG" <<'PY'
import json, os, select, sys, time

qmp_prefix, pid_s, serial_path, has_gui_s, probe_path = sys.argv[1:6]
pid = int(pid_s)
has_gui = int(has_gui_s)
in_path = qmp_prefix + ".in"
out_path = qmp_prefix + ".out"

def pid_alive(p):
    try:
        os.kill(p, 0)
        return True
    except OSError:
        return False

# Open pipe ends non-blocking once QEMU opens the matching ends
deadline = time.time() + 180.0
fd_in = None
fd_out = None
while time.time() < deadline:
    if not pid_alive(pid):
        raise RuntimeError("QEMU exited before QMP pipe became ready")
    if fd_out is None:
        try:
            fd_out = os.open(out_path, os.O_RDONLY | os.O_NONBLOCK)
        except OSError:
            pass
    if fd_in is None:
        try:
            fd_in = os.open(in_path, os.O_WRONLY | os.O_NONBLOCK)
        except OSError:
            pass
    if fd_in is not None and fd_out is not None:
        break
    time.sleep(0.25)

if fd_in is None or fd_out is None:
    raise RuntimeError(f"timed out opening QMP pipes {in_path}/{out_path}")

def qmp_recv_obj(buf, timeout_s=15.0):
    end = time.time() + timeout_s
    while True:
        nl = buf.find(b"\n")
        if nl != -1:
            line = buf[:nl].decode("utf-8", errors="replace").strip()
            buf = buf[nl + 1:]
            if line:
                return json.loads(line), buf
        rem = end - time.time()
        if rem <= 0:
            raise RuntimeError("timed out waiting for QMP response")
        r, _, _ = select.select([fd_out], [], [], min(rem, 0.5))
        if r:
            chunk = os.read(fd_out, 4096)
            if not chunk:
                raise RuntimeError("QMP pipe EOF")
            buf += chunk

buf = b""
greeting, buf = qmp_recv_obj(buf, 30.0)
os.write(fd_in, b'{"execute":"qmp_capabilities"}\n')
while True:
    msg, buf = qmp_recv_obj(buf, 15.0)
    if "return" in msg:
        break

os.write(fd_in, b'{"execute":"query-mice"}\n')
mice = None
while True:
    msg, buf = qmp_recv_obj(buf, 15.0)
    if "return" in msg:
        mice = msg["return"]
        break

if not mice:
    raise RuntimeError("query-mice returned empty list")

active = [m for m in mice if m.get("current")]
if not active:
    raise RuntimeError(f"no current active mouse in query-mice: {mice}")

cur = active[0]
print(f"QMP query-mice active: name={cur.get('name')} absolute={cur.get('absolute')} index={cur.get('index')}")
if not cur.get("absolute"):
    raise RuntimeError(f"active mouse is NOT absolute: {cur}")
print("CHECK qmp-query-mice-absolute: PASS")

# Wait for kernel/userspace boot settle (and cursor probe samples when GUI is active)
boot_deadline = time.time() + (35.0 if has_gui else 25.0)
saw_serial = False
while time.time() < boot_deadline:
    if not pid_alive(pid):
        raise RuntimeError("QEMU exited unexpectedly during boot")
    if os.path.exists(serial_path) and os.path.getsize(serial_path) > 0:
        saw_serial = True
        with open(serial_path, "r", errors="replace") as f:
            txt = f.read()
        if "panic(" in txt or "Kernel Panic" in txt or "Debugger called" in txt:
            raise RuntimeError("kernel panic detected in serial log")
        if has_gui and os.path.exists(probe_path) and os.path.getsize(probe_path) > 0:
            with open(probe_path, "r", errors="replace") as pf:
                if len(pf.readlines()) >= 3:
                    break
        if not has_gui and ("WindowServer" in txt or "SkyLight" in txt or "loginwindow" in txt or "launchd" in txt):
            time.sleep(3.0)
            break
    time.sleep(1.0)

if not saw_serial:
    raise RuntimeError("no serial output produced by guest VM")

try:
    os.write(fd_in, b'{"execute":"quit"}\n')
except OSError:
    pass
os.close(fd_in)
os.close(fd_out)
PY
then
    echo "=== QEMU LOG TAIL ===" >&2
    tail -n 30 "$QEMU_LOG" >&2 || true
    gate_die "QMP query-mice / boot verification failed"
fi

# Wait cleanly for QEMU to exit after QMP quit
_w=0
while [ "$_w" -lt 25 ] && kill -0 "$QEMU_PID" 2>/dev/null; do
    sleep 0.2
    _w=$((_w + 1))
done
if kill -0 "$QEMU_PID" 2>/dev/null; then
    kill -TERM "$QEMU_PID" 2>/dev/null || true
    wait "$QEMU_PID" 2>/dev/null || true
fi
QEMU_PID=""

# --------------------------------------------------------------------------
# Step 5: Verify probe log (when GUI present) and zero panics in serial log
# --------------------------------------------------------------------------
if [ "$HAS_GUI" -eq 1 ]; then
    "$PROBE_TOOL" --verify-log "$PROBE_LOG" || gate_die "Cocoa window/cursor probe verification failed"
    echo "CHECK cocoa-window-cursor: PASS"
fi

gate_assert_serial_clean "$SERIAL_LOG"
echo "CHECK zero-panics: PASS"
gate_info "PASS"
echo "HB-P2-LIVE-49-launcher: PASS"
