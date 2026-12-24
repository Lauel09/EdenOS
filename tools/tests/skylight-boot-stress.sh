#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# skylight-boot-stress.sh -- STAB-2h arm64 HVF cold-boot stress harness for
# CoreServices/SkyLightServer & CoreServices/loginwindow boot-time SIGSEGV.
#
# Runs N cold boots (default 6, overridable via STRESS_BOOTS or --boots N) of
# the arm64 desktop image via tools/qemu/eden-desktop.sh, parses each serial
# log for SkyLightServer/loginwindow crash signatures and fatal kernel/launchd
# markers, extracts any guest .ips crash reports/backtraces to the evidence
# directory, and prints STRESS-CRASHES=<n>.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
GATE_REQUIRE_TC=0
. "$SCRIPT_DIR/lib/gate-common.sh"

STRESS_BOOTS="${STRESS_BOOTS:-6}"
STRESS_TIMEOUT="${STRESS_TIMEOUT:-120}"
STRESS_SETTLE="${STRESS_SETTLE:-10}"
STRESS_HIDPI="${STRESS_HIDPI:-1}"
STRESS_PRESET="${STRESS_PRESET:-1280x800}"
STRESS_SMP="${STRESS_SMP:-2}"
STRESS_AUTOLOGIN="${STRESS_AUTOLOGIN:-1}"
STRESS_RESTART_LW="${STRESS_RESTART_LW:-0}"
STRESS_OUT_DIR="${STRESS_OUT_DIR:-}"
ARCH_ARG="arm64"

while [ "$#" -gt 0 ]; do
    case "$1" in
        --boots)
            [ "$#" -ge 2 ] || gate_die "--boots requires a positive integer"
            STRESS_BOOTS="$2"
            shift 2
            ;;
        --boots=*)
            STRESS_BOOTS="${1#--boots=}"
            shift
            ;;
        --timeout)
            [ "$#" -ge 2 ] || gate_die "--timeout requires seconds"
            STRESS_TIMEOUT="$2"
            shift 2
            ;;
        --timeout=*)
            STRESS_TIMEOUT="${1#--timeout=}"
            shift
            ;;
        --settle)
            [ "$#" -ge 2 ] || gate_die "--settle requires seconds"
            STRESS_SETTLE="$2"
            shift 2
            ;;
        --settle=*)
            STRESS_SETTLE="${1#--settle=}"
            shift
            ;;
        --hidpi)
            [ "$#" -ge 2 ] || gate_die "--hidpi requires 1 or 2"
            STRESS_HIDPI="$2"
            shift 2
            ;;
        --hidpi=*)
            STRESS_HIDPI="${1#--hidpi=}"
            shift
            ;;
        --preset)
            [ "$#" -ge 2 ] || gate_die "--preset requires WxH"
            STRESS_PRESET="$2"
            shift 2
            ;;
        --preset=*)
            STRESS_PRESET="${1#--preset=}"
            shift
            ;;
        --smp)
            [ "$#" -ge 2 ] || gate_die "--smp requires a positive integer"
            STRESS_SMP="$2"
            shift 2
            ;;
        --smp=*)
            STRESS_SMP="${1#--smp=}"
            shift
            ;;
        --no-autologin)
            STRESS_AUTOLOGIN=0
            shift
            ;;
        --restart-lw)
            STRESS_RESTART_LW=1
            shift
            ;;
        --out-dir)
            [ "$#" -ge 2 ] || gate_die "--out-dir requires a path"
            STRESS_OUT_DIR="$2"
            shift 2
            ;;
        --out-dir=*)
            STRESS_OUT_DIR="${1#--out-dir=}"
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
        -h|--help)
            echo "Usage: $0 [--boots N] [--timeout SEC] [--settle SEC] [--hidpi 1|2] [--preset WxH] [--no-autologin] [--restart-lw] [--out-dir DIR] [--arch arm64]"
            exit 0
            ;;
        *)
            gate_die "Unknown argument: $1"
            ;;
    esac
done

gate_init "SKYLIGHT-boot-stress" --arch "$ARCH_ARG"
[ "$GATE_ARCHES" = "arm64" ] || gate_die "skylight-boot-stress runs on --arch arm64 HVF only (got: $GATE_ARCHES)"

LAUNCHER="$GATE_ROOT/tools/qemu/eden-desktop.sh"
[ -f "$LAUNCHER" ] || gate_die "missing launcher: $LAUNCHER"

if [ -z "$STRESS_OUT_DIR" ]; then
    STRESS_OUT_DIR="$GATE_BUILD/evidence/stab-2h"
fi
mkdir -p "$STRESS_OUT_DIR/ips" "$STRESS_OUT_DIR/serial"

TMP_RUN=$(mktemp -d "${TMPDIR:-/tmp}/eden-stab2h-stress.XXXXXX")
SLOT=""
QEMU_PID=""

stop_qemu() {
    if [ -n "$QEMU_PID" ] && kill -0 "$QEMU_PID" 2>/dev/null; then
        kill -TERM "$QEMU_PID" 2>/dev/null || true
        _w=0
        while [ "$_w" -lt 25 ] && kill -0 "$QEMU_PID" 2>/dev/null; do
            sleep 0.2
            _w=$((_w + 1))
        done
        kill -KILL "$QEMU_PID" 2>/dev/null || true
        wait "$QEMU_PID" 2>/dev/null || true
    fi
    QEMU_PID=""
}

cleanup() {
    _rc=$?
    stop_qemu
    [ -z "$SLOT" ] || rm -rf "${GATE_COORD:?}/bootslot.${SLOT:?}"
    rm -rf "${TMP_RUN:?}"
    exit "$_rc"
}
trap cleanup EXIT INT TERM HUP

gate_info "Acquiring boot slot (boots=${STRESS_BOOTS}, timeout=${STRESS_TIMEOUT}s, settle=${STRESS_SETTLE}s, smp=${STRESS_SMP}, hidpi=${STRESS_HIDPI}, autologin=${STRESS_AUTOLOGIN})"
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
printf 'STAB-2h-STRESS %s skylight-boot-stress\n' "$$" > "$GATE_COORD/bootslot.$SLOT/owner"

gate_arch_vars arm64
[ -f "$EDEN_SYSROOT/System/Library/Kernels/kernel" ] \
    || gate_die "missing bootable arm64 kernel in $EDEN_SYSROOT"

STAGE_SYSROOT="$TMP_RUN/stage-root"
if ! cp -cR "$EDEN_SYSROOT" "$STAGE_SYSROOT" 2>/dev/null; then
    rm -rf "$STAGE_SYSROOT"
    mkdir -p "$STAGE_SYSROOT"
    cp -a "$EDEN_SYSROOT/." "$STAGE_SYSROOT/"
fi

mkdir -p "$STAGE_SYSROOT/usr/local/bin" "$STAGE_SYSROOT/System/Library/LaunchDaemons"

cat > "$STAGE_SYSROOT/usr/local/bin/stab2h-boot-probe.sh" <<RUNNER
#!/bin/sh
set -u
_ready_path="/tmp/loginwindow.ready"
if [ "${STRESS_AUTOLOGIN}" = "0" ]; then
    _ready_path="/var/run/eden-loginwindow.sock"
fi
_w=0
while [ "\$_w" -lt 70 ]; do
    if [ -e "\$_ready_path" ]; then
        break
    fi
    sleep 1
    _w=\$((_w + 1))
done
if [ -e "\$_ready_path" ]; then
    echo "STAB2H_LW_READY=1 wait=\${_w}s path=\${_ready_path}"
else
    echo "STAB2H_LW_READY=0 wait=\${_w}s path=\${_ready_path}"
fi

if [ "${STRESS_RESTART_LW}" = "1" ]; then
    echo "STAB2H_RESTART_LW=1"
    killall -TERM loginwindow 2>/dev/null || true
    sleep 5
fi

sleep "${STRESS_SETTLE}"

_sl=0
_lw=0
if ps -ax 2>/dev/null | grep -v grep | grep -q SkyLightServer; then
    _sl=1
fi
if ps -ax 2>/dev/null | grep -v grep | grep -q loginwindow; then
    _lw=1
fi
echo "STAB2H_SKYLIGHT_ALIVE=\$_sl"
echo "STAB2H_LOGINWINDOW_ALIVE=\$_lw"

_ips_count=0
for _dir in /Library/Logs/DiagnosticReports /var/root/Library/Logs/DiagnosticReports /tmp; do
    [ -d "\$_dir" ] || continue
    for _f in "\$_dir"/*.ips "\$_dir"/*.crash; do
        [ -f "\$_f" ] || continue
        _ips_count=\$((_ips_count + 1))
        _bn=\$(basename "\$_f")
        echo "=== STAB2H_IPS_BEGIN \${_bn} ==="
        cat "\$_f" 2>/dev/null || true
        echo ""
        echo "=== STAB2H_IPS_END \${_bn} ==="
    done
done
echo "STAB2H_IPS_COUNT=\$_ips_count"
echo "STAB2H_PROBE_DONE=1"
exit 0
RUNNER
chmod 755 "$STAGE_SYSROOT/usr/local/bin/stab2h-boot-probe.sh"

cat > "$STAGE_SYSROOT/System/Library/LaunchDaemons/org.edenos.stab2h-boot-probe.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>Label</key>
	<string>org.edenos.stab2h-boot-probe</string>
	<key>ProgramArguments</key>
	<array>
		<string>/bin/sh</string>
		<string>/usr/local/bin/stab2h-boot-probe.sh</string>
	</array>
	<key>StandardOutPath</key>
	<string>/dev/console</string>
	<key>StandardErrorPath</key>
	<string>/dev/console</string>
	<key>RunAtLoad</key>
	<true/>
</dict>
</plist>
PLIST

extract_ips_from_serial() {
    _serial="$1"
    _boot_idx="$2"
    _out_ips_dir="$3"
    python3 - "$_serial" "$_boot_idx" "$_out_ips_dir" << 'PYEOF'
import os, re, sys

serial_path, boot_idx, out_dir = sys.argv[1], sys.argv[2], sys.argv[3]
if not os.path.isfile(serial_path):
    sys.exit(0)
with open(serial_path, "r", errors="replace") as f:
    text = f.read()

pat = re.compile(r"=== STAB2H_IPS_BEGIN ([^\r\n]+) ===\r?\n(.*?)\r?\n=== STAB2H_IPS_END [^\r\n]+ ===", re.S)
saved = 0
for m in pat.finditer(text):
    name = re.sub(r"[^A-Za-z0-9._-]", "_", m.group(1).strip())
    body = m.group(2).replace("\r\n", "\n").replace("\r", "\n")
    out_path = os.path.join(out_dir, f"boot{boot_idx}-{name}")
    with open(out_path, "w") as out:
        out.write(body)
        if not body.endswith("\n"):
            out.write("\n")
    print(f"SAVED-IPS: {out_path} ({len(body)} bytes)")
    saved += 1
PYEOF
}

AUTOLOGIN_FLAG=""
if [ "$STRESS_AUTOLOGIN" = "1" ]; then
    AUTOLOGIN_FLAG="--autologin"
fi

BASE_IMG_DIR="$TMP_RUN/base-img"
CRASHES=0
BOOT_IDX=1

while [ "$BOOT_IDX" -le "$STRESS_BOOTS" ]; do
    BOOT_SERIAL="$TMP_RUN/serial-${BOOT_IDX}.log"
    BOOT_QEMU_LOG="$TMP_RUN/qemu-${BOOT_IDX}.log"

    if [ "$BOOT_IDX" -eq 1 ]; then
        mkdir -p "$BASE_IMG_DIR"
        REUSE_FLAG=""
        CUR_TIMEOUT=$((STRESS_TIMEOUT + 180))
    else
        REUSE_FLAG="--reuse-img"
        CUR_TIMEOUT="$STRESS_TIMEOUT"
    fi

    gate_info "Boot ${BOOT_IDX}/${STRESS_BOOTS}: launching arm64 HVF desktop"
    # shellcheck disable=SC2086
    EDEN_SYSROOT_ARM64="$STAGE_SYSROOT" \
    sh "$LAUNCHER" --arch arm64 $AUTOLOGIN_FLAG $REUSE_FLAG --headless \
        --smp "$STRESS_SMP" --preset "$STRESS_PRESET" --hidpi "$STRESS_HIDPI" \
        --img-dir "$BASE_IMG_DIR" --serial-log "$BOOT_SERIAL" \
        > "$BOOT_QEMU_LOG" 2>&1 </dev/null &
    QEMU_PID=$!

    ELAPSED=0
    DONE=0
    while [ "$ELAPSED" -lt "$CUR_TIMEOUT" ]; do
        if [ -f "$BOOT_SERIAL" ] && grep -q "STAB2H_PROBE_DONE=1" "$BOOT_SERIAL"; then
            DONE=1
            break
        fi
        if ! kill -0 "$QEMU_PID" 2>/dev/null; then
            break
        fi
        sleep 2
        ELAPSED=$((ELAPSED + 2))
    done

    stop_qemu

    SAVED_SERIAL="$STRESS_OUT_DIR/serial/boot-${BOOT_IDX}.serial.log"
    if [ -f "$BOOT_SERIAL" ]; then
        cp "$BOOT_SERIAL" "$SAVED_SERIAL"
        extract_ips_from_serial "$BOOT_SERIAL" "$BOOT_IDX" "$STRESS_OUT_DIR/ips"
    fi

    BOOT_CRASH=0
    CRASH_REASON=""

    if [ ! -f "$BOOT_SERIAL" ]; then
        BOOT_CRASH=1
        CRASH_REASON="missing_serial_log"
    else
        # Check for SkyLightServer / loginwindow crash signatures or fatal markers
        # (exclude ReportCrash's normal startup registration of EXC_MASK_CORPSE_NOTIFY)
        _fatal=$(grep -v 'EXC_MASK_CORPSE_NOTIFY' "$BOOT_SERIAL" | grep -nE 'SIGSEGV|EXC_BAD_ACCESS|EXC_BAD_INSTRUCTION|EXC_CRASH|EXC_CORPSE_NOTIFY|corpse|killed by signal (11|4|6|10)|Job com\.apple\.(WindowServer|loginwindow) crashed|panic\(|Kernel Panic|Debugger called|EDEN_ASSERT_FAIL' || true)
        if [ -n "$_fatal" ]; then
            BOOT_CRASH=1
            CRASH_REASON="fatal_crash_marker"
            echo "=== BOOT ${BOOT_IDX} FATAL MARKERS ($SAVED_SERIAL) ==="
            printf '%s\n' "$_fatal" | head -n 30
        fi
        if [ "$DONE" -ne 1 ]; then
            BOOT_CRASH=1
            CRASH_REASON="${CRASH_REASON:+$CRASH_REASON+}timeout_or_early_exit(${ELAPSED}s)"
        fi
        if grep -q "STAB2H_SKYLIGHT_ALIVE=0" "$BOOT_SERIAL"; then
            BOOT_CRASH=1
            CRASH_REASON="${CRASH_REASON:+$CRASH_REASON+}skylight_dead"
        fi
        if grep -q "STAB2H_LOGINWINDOW_ALIVE=0" "$BOOT_SERIAL"; then
            BOOT_CRASH=1
            CRASH_REASON="${CRASH_REASON:+$CRASH_REASON+}loginwindow_dead"
        fi
        if grep -qE "STAB2H_IPS_COUNT=[1-9]" "$BOOT_SERIAL"; then
            BOOT_CRASH=1
            CRASH_REASON="${CRASH_REASON:+$CRASH_REASON+}ips_generated"
        fi
    fi

    if [ "$BOOT_CRASH" -ne 0 ]; then
        CRASHES=$((CRASHES + 1))
        echo "BOOT ${BOOT_IDX}/${STRESS_BOOTS}: CRASH (${CRASH_REASON}, elapsed=${ELAPSED}s, serial=${SAVED_SERIAL})"
    else
        echo "BOOT ${BOOT_IDX}/${STRESS_BOOTS}: PASS (elapsed=${ELAPSED}s, serial=${SAVED_SERIAL})"
    fi

    BOOT_IDX=$((BOOT_IDX + 1))
done

echo "STRESS-BOOTS=${STRESS_BOOTS}"
echo "STRESS-CRASHES=${CRASHES}"
if [ "$CRASHES" -gt 0 ]; then
    exit 1
fi
exit 0
