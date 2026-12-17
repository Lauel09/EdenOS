#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-phase4-cocoa-gate.sh -- Cold BULKTEST Phase 4 Exit Gate (arm64 & amd64):
# Launches an unmodified stock-SDK macOS Cocoa .app on live SkyLightServer
# + live com.apple.iohideventsystem (hidd), verifies non-black rendered window
# pixels, injects real QMP mouse click, menu interaction, and keyboard typing,
# dumps before/after framebuffer PNGs, and emits UNMODIFIED-COCOA-GATE-PASS.
#
# Usage:
#   HB-phase4-cocoa-gate.sh [--arch arm64|amd64|both]
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ARCH_MODE="both"
while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch)
            [ "$#" -ge 2 ] || { echo "HB-phase4-cocoa-gate: --arch requires a value" >&2; exit 2; }
            ARCH_MODE="$2"
            shift 2
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            shift
            ;;
        *)
            echo "HB-phase4-cocoa-gate: unknown arg: $1 (expected --arch arm64|amd64|both)" >&2
            exit 2
            ;;
    esac
done

case "$ARCH_MODE" in
    arm64|amd64|both) ;;
    *) echo "HB-phase4-cocoa-gate: invalid --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
LOCK="$COORD/buildlock"
OUT_BASE="${GATE_OUT:-$ROOT/../out/HB-phase4-cocoa-gate}"

mkdir -p "$OUT_BASE"

if [ "${SKIP_BUILD:-0}" != "1" ]; then
    "$ROOT/tools/tests/HB-phase4-cocoa-build.sh" --arch "$ARCH_MODE"
fi

acquire_buildlock() {
    mkdir -p "$COORD"
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
            rm -rf "$LOCK"
            continue
        fi
        sleep 2
    done
    printf 'HB-phase4-cocoa-gate %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}

release_buildlock() {
    rm -rf "$LOCK"
    trap - EXIT
}

stage_guest_cmds() {
    _sysroot="$1"
    mkdir -p "$_sysroot/usr/local/share"
    cat > "$_sysroot/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export HOME=/tmp
echo "COCOA-GATE: checking live daemons"
launchctl list | grep -E "WindowServer|hidd|iohideventsystem" || true
if [ ! -x /Applications/HBPhase4Cocoa.app/Contents/MacOS/HBPhase4Cocoa ]; then
    echo "COCOA-GATE-FAIL: missing /Applications/HBPhase4Cocoa.app"
    exit 1
fi

LOG=/tmp/hb-cocoa-app.log
: > "$LOG"
/Applications/HBPhase4Cocoa.app/Contents/MacOS/HBPhase4Cocoa > "$LOG" 2>&1 &
APPPID=$!

# Stream app output to serial while waiting for all 4 markers
LAST=0
DEADLINE=120
ELAPSED=0
READY=0; BTN=0; MENU=0; TXT=0
while [ "$ELAPSED" -lt "$DEADLINE" ]; do
    CUR=$(wc -l < "$LOG" 2>/dev/null | tr -d ' ')
    CUR=${CUR:-0}
    if [ "$CUR" -gt "$LAST" ]; then
        sed -n "$((LAST + 1)),${CUR}p" "$LOG"
        LAST=$CUR
    fi
    grep -q "COCOA-APP-READY" "$LOG" && READY=1
    grep -q "COCOA-BUTTON-CLICKED count=1" "$LOG" && BTN=1
    grep -q "COCOA-MENU-ACTION-FIRED count=1" "$LOG" && MENU=1
    grep -q "COCOA-TEXTFIELD-VALUE=eden" "$LOG" && TXT=1
    if [ "$READY" = 1 ] && [ "$BTN" = 1 ] && [ "$MENU" = 1 ] && [ "$TXT" = 1 ]; then
        sleep 2
        break
    fi
    if ! kill -0 "$APPPID" 2>/dev/null; then
        wait "$APPPID" 2>/dev/null
        APP_RC=$?
        CUR=$(wc -l < "$LOG" 2>/dev/null | tr -d ' ')
        CUR=${CUR:-0}
        if [ "$CUR" -gt "$LAST" ]; then
            sed -n "$((LAST + 1)),${CUR}p" "$LOG"
        fi
        echo "COCOA-GATE: app exited early rc=$APP_RC"
        for cr in /Library/Logs/DiagnosticReports/*HBPhase4Cocoa* /tmp/*HBPhase4Cocoa*crash*; do
            if [ -f "$cr" ]; then
                echo "=== CRASH REPORT: $cr ==="
                head -n 60 "$cr"
            fi
        done
        break
    fi
    sleep 1
    ELAPSED=$((ELAPSED + 1))
done

kill "$APPPID" 2>/dev/null || true
wait "$APPPID" 2>/dev/null || true

echo "COCOA-GATE-SUMMARY ready=$READY btn=$BTN menu=$MENU txt=$TXT"
if [ "$READY" = 1 ] && [ "$BTN" = 1 ] && [ "$MENU" = 1 ] && [ "$TXT" = 1 ]; then
    echo "GATE-OK"
    exit 0
else
    echo "COCOA-GATE-FAIL"
    exit 1
fi
GUEST
    chmod 755 "$_sysroot/usr/local/share/gate-cmds.sh"
}

run_arm64_gate() {
    _out="$OUT_BASE/arm64"
    mkdir -p "$_out"
    rm -f "$_out/qmp.sock" "$_out/qmp.exit" "$_out/before.png" "$_out/after.png"

    acquire_buildlock
    stage_guest_cmds "$BUILD/sysroot-arm64"
    release_buildlock

    echo "HB-phase4-cocoa-gate[arm64]: booting cold QEMU guest (ramfb + virtio-hid + QMP)"
    GATE_MODE=serial \
    GATE_OUT="$_out" \
    GATE_QMP_SCRIPT="$ROOT/tools/tests/HB-phase4-cocoa-qmp.py" \
    GATE_EXTRA_QEMU="-device ramfb -device virtio-keyboard-pci,id=vkbd -device virtio-tablet-pci,id=vtab -device virtio-mouse-pci,id=vmouse -qmp unix:$_out/qmp.sock,server,nowait" \
    GATE_CMD_TIMEOUT_S=180 \
    GATE_TIMEOUT_S=600 \
    sh "$ROOT/tools/tests/A64-gate-boot.sh"

    _qmp_rc=$(cat "$_out/qmp.exit" 2>/dev/null || echo "missing")
    if [ "$_qmp_rc" != "0" ]; then
        echo "HB-phase4-cocoa-gate[arm64]: FAIL qmp.exit=$_qmp_rc (see $_out/qmp.log)" >&2
        cat "$_out/qmp.log" >&2 || true
        exit 1
    fi
    for png in "$_out/before.png" "$_out/after.png"; do
        [ -s "$png" ] || { echo "HB-phase4-cocoa-gate[arm64]: FAIL missing $png" >&2; exit 1; }
    done
    echo "HB-phase4-cocoa-gate[arm64]: before.png=$_out/before.png after.png=$_out/after.png"
    echo "UNMODIFIED-COCOA-GATE-ARM64-PASS"
}

run_amd64_gate() {
    _out="$OUT_BASE/amd64"
    mkdir -p "$_out"
    rm -f "$_out/qmp.sock" "$_out/qmp.exit" "$_out/before.png" "$_out/after.png" "$_out/serial.log"

    QEMU="${QEMU_X86_64:-/opt/homebrew/bin/qemu-system-x86_64}"
    FW="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
    [ -x "$QEMU" ] || { echo "HB-phase4-cocoa-gate[amd64]: missing $QEMU" >&2; exit 2; }
    [ -f "$FW" ] || { echo "HB-phase4-cocoa-gate[amd64]: missing $FW" >&2; exit 2; }

    acquire_buildlock
    stage_guest_cmds "$BUILD/sysroot-amd64"
    echo "HB-phase4-cocoa-gate[amd64]: building x86_64 image from $BUILD/sysroot-amd64"
    sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real \
        --root "$BUILD/sysroot-amd64" --output "$_out/gate.img" > "$_out/mkimage.log" 2>&1
    release_buildlock

    echo "HB-phase4-cocoa-gate[amd64]: booting cold x86_64 QEMU guest (q35 + virtio-hid + QMP)"
    python3 - "$QEMU" "$FW" "$_out/gate.esp.img" "$_out/gate.hfs.img" \
        "$_out/serial.log" "$_out/qemu.log" "$_out/qmp.sock" \
        "$ROOT/tools/tests/HB-phase4-cocoa-qmp.py" "$_out" "${AMD64_GATE_TIMEOUT:-420}" << 'PY'
import os, re, select, subprocess, sys, time

qemu, fw, esp, hfs, serial_path, qerr_path, qmp_sock, qmp_script, out_dir, timeout_s = sys.argv[1:11]
timeout = float(timeout_s)

argv = [
    qemu, "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg",
    "-device", "virtio-rng-pci",
    "-device", "virtio-keyboard-pci,id=vkbd",
    "-device", "virtio-tablet-pci,id=vtab",
    "-device", "virtio-mouse-pci,id=vmouse",
    "-qmp", f"unix:{qmp_sock},server,nowait",
    "-drive", f"file={esp},format=raw,file.locking=off",
    "-drive", f"file={hfs},format=raw,file.locking=off",
    "-drive", f"if=pflash,format=raw,readonly=on,file={fw}",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

logf = open(serial_path, "wb", buffering=0)
errf = open(qerr_path, "wb", buffering=0)
qmp_logf = open(os.path.join(out_dir, "qmp.log"), "wb", buffering=0)

proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf, bufsize=0)
qmp_proc = subprocess.Popen(
    [sys.executable, "-u", qmp_script, qmp_sock, serial_path, out_dir],
    stdout=qmp_logf, stderr=subprocess.STDOUT,
)

def clean(b):
    s = b.decode("utf-8", "replace").replace("\r", "")
    return re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)

buf = bytearray()
sent_login = False
sent_gate = False
gate_ok = False
gate_fail = False
deadline = time.time() + timeout

try:
    while time.time() < deadline:
        r, _, _ = select.select([proc.stdout], [], [], 0.25)
        if r:
            chunk = os.read(proc.stdout.fileno(), 4096)
            if not chunk:
                break
            logf.write(chunk)
            buf.extend(chunk)
            text = clean(bytes(buf[-16384:]))
            if not sent_login and re.search(r"login:\s*$", text):
                proc.stdin.write(b"root\n")
                proc.stdin.flush()
                sent_login = True
            elif sent_login and not sent_gate and re.search(r"root@[^\n]*#\s*$", text):
                proc.stdin.write(b"sh /usr/local/share/gate-cmds.sh\n")
                proc.stdin.flush()
                sent_gate = True
            if "GATE-OK" in text:
                gate_ok = True
                break
            if "COCOA-GATE-FAIL" in text:
                gate_fail = True
                break
        if proc.poll() is not None:
            break
finally:
    if qmp_proc.poll() is None:
        try:
            qmp_proc.wait(timeout=15)
        except subprocess.TimeoutExpired:
            qmp_proc.terminate()
            try:
                qmp_proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                qmp_proc.kill()
    with open(os.path.join(out_dir, "qmp.exit"), "w", encoding="utf-8") as ef:
        ef.write(f"{qmp_proc.returncode}\n")
    proc.terminate()
    try:
        proc.wait(timeout=5)
    except subprocess.TimeoutExpired:
        proc.kill()
    logf.close()
    errf.close()
    qmp_logf.close()

if not gate_ok or gate_fail:
    raise SystemExit(1)
PY

    _qmp_rc=$(cat "$_out/qmp.exit" 2>/dev/null || echo "missing")
    if [ "$_qmp_rc" != "0" ]; then
        echo "HB-phase4-cocoa-gate[amd64]: FAIL qmp.exit=$_qmp_rc (see $_out/qmp.log)" >&2
        cat "$_out/qmp.log" >&2 || true
        exit 1
    fi
    for png in "$_out/before.png" "$_out/after.png"; do
        [ -s "$png" ] || { echo "HB-phase4-cocoa-gate[amd64]: FAIL missing $png" >&2; exit 1; }
    done
    echo "HB-phase4-cocoa-gate[amd64]: before.png=$_out/before.png after.png=$_out/after.png"
    echo "UNMODIFIED-COCOA-GATE-AMD64-PASS"
}

case "$ARCH_MODE" in
    arm64) run_arm64_gate ;;
    amd64) run_amd64_gate ;;
    both)
        run_arm64_gate
        run_amd64_gate
        ;;
esac

echo "UNMODIFIED-COCOA-GATE-PASS ($ARCH_MODE)"
