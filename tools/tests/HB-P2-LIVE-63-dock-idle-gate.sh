#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P2-LIVE-63-dock-idle-gate.sh -- P2-LIVE-63 CoreServices/Dock idle polling
# elimination and redundant SkyLight IPC reduction gate.
#
# Modes:
#   --host-only | --self-test:
#       Zero-VM host verification. Checks production wiring in CoreServices/Dock/main.m,
#       runs verify-code.sh --asan on the host unit test (calling production
#       DockIdlePolicy.h + SIGCHLD self-pipe wakeup + pre-fix negative proof),
#       runs verify-code.sh on production sources, and runs verify-bin.sh on
#       staged arm64 + amd64 Dock binaries.
#   --arch arm64 [--duration 30]:
#       Nightly arm64 HVF headless desktop verification. Boots EdenOS desktop
#       via tools/qemu/eden-desktop.sh, measures Dock idle CPU (<= 300 ms over
#       30s), verifies SIGCHLD reaping + zero zombies + zero .ips crashes.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

SELF_TEST=0
DURATION=30
ARCH_ARG="arm64"

while [ "$#" -gt 0 ]; do
    case "$1" in
        --host-only|--self-test)
            SELF_TEST=1
            shift
            ;;
        --duration)
            [ "$#" -ge 2 ] || gate_die "--duration requires seconds"
            DURATION="$2"
            shift 2
            ;;
        --duration=*)
            DURATION="${1#--duration=}"
            shift
            ;;
        --arch)
            [ "$#" -ge 2 ] || gate_die "--arch requires arm64|amd64|both"
            ARCH_ARG="$2"
            shift 2
            ;;
        --arch=*)
            ARCH_ARG="${1#--arch=}"
            shift
            ;;
        -h|--help)
            echo "Usage: $0 [--host-only|--self-test] [--arch arm64] [--duration <sec>]"
            exit 0
            ;;
        *)
            gate_die "Unknown argument: $1"
            ;;
    esac
done

if [ "$SELF_TEST" -eq 1 ]; then
    gate_init "P2-LIVE-63-dock-idle" --arch both --host-only
else
    gate_init "P2-LIVE-63-dock-idle" --arch "$ARCH_ARG"
fi

POLICY_HDR="$GATE_ROOT/CoreServices/Dock/DockIdlePolicy.h"
DOCK_SRC="$GATE_ROOT/CoreServices/Dock/main.m"
UNIT_TEST="$GATE_ROOT/tools/tests/unittests/dock/p2_live63_dock_idle_test.c"
LAUNCHER="$GATE_ROOT/tools/qemu/eden-desktop.sh"

[ -f "$POLICY_HDR" ] || gate_die "missing policy header: $POLICY_HDR"
[ -f "$DOCK_SRC" ] || gate_die "missing Dock source: $DOCK_SRC"
[ -f "$UNIT_TEST" ] || gate_die "missing unit test: $UNIT_TEST"

FAILS=0
record_check() {
    _name="$1"
    _ok="$2"
    _detail="${3:-}"
    if [ "$_ok" -eq 1 ]; then
        if [ -n "$_detail" ]; then
            echo "CHECK ${_name}: PASS (${_detail})"
        else
            echo "CHECK ${_name}: PASS"
        fi
    else
        FAILS=$((FAILS + 1))
        if [ -n "$_detail" ]; then
            echo "CHECK ${_name}: FAIL (${_detail})"
        else
            echo "CHECK ${_name}: FAIL"
        fi
    fi
}

if [ "$SELF_TEST" -eq 1 ]; then
    gate_info "Step 1: Verify Dock idle-policy, SIGCHLD self-pipe, and SkyLight wiring"

    if grep -q 'DockIdlePolicy.h' "$DOCK_SRC" \
        && grep -q 'dock_idle_compute_slice_s' "$DOCK_SRC" \
        && grep -q 'dock_idle_should_sync_harmony' "$DOCK_SRC" \
        && grep -q 'dock_idle_should_poll_win_list' "$DOCK_SRC" \
        && grep -q 'dock_idle_should_poll_display' "$DOCK_SRC" \
        && grep -q 'dock_idle_plist_needs_parse' "$DOCK_SRC" \
        && grep -q 'SLSGetFocusedWindowIDCached' "$DOCK_SRC" \
        && ! grep -q '(g_bounce_active || g_hover_render_pending) ? 0.016 : 0.25' "$DOCK_SRC"; then
        record_check "dock-idle-policy-wiring" 1 "DockIdlePolicy + stat-cached plist + SLSGetFocusedWindowIDCached wired"
    else
        record_check "dock-idle-policy-wiring" 0 "CoreServices/Dock/main.m missing DockIdlePolicy wiring or still polling at 0.25s"
    fi

    if grep -q 'dock_sigchld_fd_cb' "$DOCK_SRC" \
        && grep -q 'CFFileDescriptorCreate' "$DOCK_SRC" \
        && grep -q 'SIGCHLD' "$DOCK_SRC" \
        && grep -q 'dock_reap_children' "$DOCK_SRC" \
        && grep -q 'dock_layout_hash_locked' "$DOCK_SRC"; then
        record_check "dock-sigchld-and-hover-wiring" 1 "SIGCHLD self-pipe CFFileDescriptor + P2-LIVE-59/62 invariants preserved"
    else
        record_check "dock-sigchld-and-hover-wiring" 0 "missing SIGCHLD self-pipe or P2-LIVE-59/62 wiring in Dock/main.m"
    fi

    gate_info "Step 2: Run host ASan/UBSan unit test + code hygiene"
    if sh "$GATE_ROOT/tools/fleet/verify-code.sh" "$POLICY_HDR" "$DOCK_SRC" \
        && sh "$GATE_ROOT/tools/fleet/verify-code.sh" --asan "$UNIT_TEST"; then
        record_check "verify-code-asan-unit-test" 1 "ASan/UBSan + hygiene clean"
    else
        record_check "verify-code-asan-unit-test" 0 "verify-code.sh --asan failed"
    fi

    gate_info "Step 3: Verify staged dual-arch Dock binaries"
    for _arch in $GATE_ARCHES; do
        gate_arch_vars "$_arch"
        _dock_bin="$EDEN_SYSROOT/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock"
        if [ -f "$_dock_bin" ] && sh "$GATE_ROOT/tools/fleet/verify-bin.sh" "$_arch" "$_dock_bin"; then
            record_check "verify-bin-dock-${_arch}" 1 "staged binary clean"
        else
            record_check "verify-bin-dock-${_arch}" 0 "missing or failed verify-bin.sh"
        fi
    done

    echo "FAILS=$FAILS"
    echo "P2-LIVE-63-DOCK-IDLE-HOST-DONE"
    if [ "$FAILS" -ne 0 ]; then
        gate_die "P2-LIVE-63 dock idle host gate failed (FAILS=$FAILS)"
    fi
    gate_info "PASS"
    exit 0
fi

[ "$GATE_ARCHES" = "arm64" ] || gate_die "live dock idle gate runs on --arch arm64 only (got: $GATE_ARCHES)"
[ -f "$LAUNCHER" ] || gate_die "missing launcher: $LAUNCHER"

TMP_RUN=$(mktemp -d "${TMPDIR:-/tmp}/eden-p2-live-63-dock-idle.XXXXXX")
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

gate_info "Step 1: Verify staged arm64 Dock binary"
gate_arch_vars arm64
gate_verify_bin arm64 "$EDEN_SYSROOT/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock"

gate_info "Step 2: Acquire boot slot and stage isolated arm64 desktop root"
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
printf 'P2-LIVE-63-DOCK-IDLE %s dock-idle\n' "$$" > "$GATE_COORD/bootslot.$SLOT/owner"

SERIAL_LOG="$TMP_RUN/serial.log"
QEMU_LOG="$TMP_RUN/qemu.log"
STAGE_SYSROOT="$TMP_RUN/stage-root"
IMG_DIR="$TMP_RUN/img"
EVIDENCE_LOG="${EDEN_P2_LIVE_63_DOCK_IDLE_LOG:-$GATE_BUILD/evidence/p2-live-63-dock-idle-arm64.log}"

if ! cp -cR "$EDEN_SYSROOT" "$STAGE_SYSROOT" 2>/dev/null; then
    rm -rf "$STAGE_SYSROOT"
    mkdir -p "$STAGE_SYSROOT"
    cp -a "$EDEN_SYSROOT/." "$STAGE_SYSROOT/"
fi

mkdir -p "$STAGE_SYSROOT/usr/local/bin" "$STAGE_SYSROOT/System/Library/LaunchDaemons"

cat > "$STAGE_SYSROOT/usr/local/bin/p2-live63-dock-idle-runner.sh" <<RUNNER
#!/bin/sh
set -u
_w=0
while [ "\$_w" -lt 90 ]; do
    if [ -f /tmp/loginwindow.ready ] && pgrep -x Dock >/dev/null 2>&1; then
        break
    fi
    sleep 1
    _w=\$((_w + 1))
done
sleep 5

_fails=0
_dock_pid=\$(pgrep -x Dock 2>/dev/null | head -n 1 || true)

if [ -n "\$_dock_pid" ]; then
    echo "CHECK dock-running: PASS (pid=\$_dock_pid)"
else
    echo "CHECK dock-running: FAIL (pid=none)"
    _fails=\$((_fails + 1))
fi

_read_cpu_ms() {
    _p="\$1"
    _t=\$(ps -o cputime= -p "\$_p" 2>/dev/null | tr -d ' ')
    case "\$_t" in
        *:*.*)
            _min=\${_t%%:*}
            _rest=\${_t#*:}
            _sec=\${_rest%%.*}
            _cs=\${_rest#*.}
            _min=\${_min#0}; [ -n "\$_min" ] || _min=0
            _sec=\${_sec#0}; [ -n "\$_sec" ] || _sec=0
            _cs=\${_cs#0}; [ -n "\$_cs" ] || _cs=0
            echo \$((_min * 60000 + _sec * 1000 + _cs * 10))
            ;;
        *)
            echo 0
            ;;
    esac
}

if [ "\$_fails" -eq 0 ]; then
    _t0=\$(_read_cpu_ms "\$_dock_pid")
    sleep ${DURATION}
    _t1=\$(_read_cpu_ms "\$_dock_pid")
    _dock_d=\$((_t1 - _t0))
    _budget_ms=\$((${DURATION} * 10))
    if [ "\$_dock_d" -le "\$_budget_ms" ]; then
        echo "CHECK dock-idle-cpu: PASS (dock_ms=\$_dock_d budget_ms=\$_budget_ms over ${DURATION}s)"
    else
        echo "CHECK dock-idle-cpu: FAIL (dock_ms=\$_dock_d budget_ms=\$_budget_ms over ${DURATION}s)"
        _fails=\$((_fails + 1))
    fi

    _zombies=\$(ps -ax -o ppid=,stat= 2>/dev/null | awk -v p="\$_dock_pid" '\$1 == p && \$2 ~ /Z/ { c++ } END { print c + 0 }')
    if [ "\$_zombies" -eq 0 ]; then
        echo "CHECK dock-zero-zombies: PASS (zombies=0)"
    else
        echo "CHECK dock-zero-zombies: FAIL (zombies=\$_zombies)"
        _fails=\$((_fails + 1))
    fi

    _ips_count=\$(find /Library/Logs/DiagnosticReports -maxdepth 2 -name 'Dock*.ips' 2>/dev/null | wc -l | tr -d ' ')
    if [ "\$_ips_count" -eq 0 ]; then
        echo "CHECK dock-zero-ips: PASS (ips=0)"
    else
        echo "CHECK dock-zero-ips: FAIL (ips=\$_ips_count)"
        _fails=\$((_fails + 1))
    fi
fi

echo "FAILS=\$_fails"
echo "P2-LIVE-63-DOCK-IDLE-DONE"
echo "P2_LIVE63_DOCK_RC=\$_fails"
exit "\$_fails"
RUNNER
chmod 755 "$STAGE_SYSROOT/usr/local/bin/p2-live63-dock-idle-runner.sh"

cat > "$STAGE_SYSROOT/System/Library/LaunchDaemons/org.edenos.p2-live63-dock-idle.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>Label</key>
	<string>org.edenos.p2-live63-dock-idle</string>
	<key>ProgramArguments</key>
	<array>
		<string>/bin/sh</string>
		<string>/usr/local/bin/p2-live63-dock-idle-runner.sh</string>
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

gate_info "Step 3: Boot arm64 HVF desktop and measure Dock idle CPU over ${DURATION}s"
EDEN_SYSROOT_ARM64="$STAGE_SYSROOT" \
sh "$LAUNCHER" --arch arm64 --autologin --headless --preset 1280x800 --hidpi 1 \
    --img-dir "$IMG_DIR" --serial-log "$SERIAL_LOG" \
    > "$QEMU_LOG" 2>&1 </dev/null &
QEMU_PID=$!

TIMEOUT_S=$((DURATION + 240))
ELAPSED=0
DONE=0
while [ "$ELAPSED" -lt "$TIMEOUT_S" ]; do
    if [ -f "$SERIAL_LOG" ] && grep -q "P2_LIVE63_DOCK_RC=" "$SERIAL_LOG"; then
        DONE=1
        break
    fi
    if ! kill -0 "$QEMU_PID" 2>/dev/null; then
        break
    fi
    sleep 2
    ELAPSED=$((ELAPSED + 2))
done

if [ -n "$QEMU_PID" ] && kill -0 "$QEMU_PID" 2>/dev/null; then
    kill -TERM "$QEMU_PID" 2>/dev/null || true
    wait "$QEMU_PID" 2>/dev/null || true
fi
QEMU_PID=""

mkdir -p "$(dirname "$EVIDENCE_LOG")"
if [ -f "$SERIAL_LOG" ]; then
    cp "$SERIAL_LOG" "$EVIDENCE_LOG"
fi

[ "$DONE" -eq 1 ] || gate_die "guest dock idle check timed out after ${TIMEOUT_S}s (log=$EVIDENCE_LOG)"
grep -q "P2-LIVE-63-DOCK-IDLE-DONE" "$SERIAL_LOG" \
    || gate_die "missing P2-LIVE-63-DOCK-IDLE-DONE marker (log=$EVIDENCE_LOG)"
grep -q "FAILS=0" "$SERIAL_LOG" \
    || gate_die "dock idle check reported FAILS!=0 (log=$EVIDENCE_LOG)"
grep -q "P2_LIVE63_DOCK_RC=0" "$SERIAL_LOG" \
    || gate_die "guest runner exited non-zero (log=$EVIDENCE_LOG)"

gate_assert_serial_clean "$SERIAL_LOG"
echo "CHECK zero-panics-and-crashes: PASS"
echo "CHECK p2-live-63-dock-idle-arm64: PASS"
gate_info "PASS"
