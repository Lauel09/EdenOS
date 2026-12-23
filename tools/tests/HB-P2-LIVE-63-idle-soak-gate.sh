#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P2-LIVE-63-idle-soak-gate.sh -- P2-LIVE-63 idle desktop CPU (<2%) &
# 10-minute RSS flatness verification gate (Pulse, cfprefsd, Hex Fiend).
#
# Modes:
#   --host-only | --self-test:
#       Zero-VM verification. Compiles host macOS probe + cross-compiles
#       EdenOS arm64 & amd64 (-march=penryn -mno-avx -mno-avx2 -mno-fma)
#       probes, runs verify-code.sh --asan, runs verify-bin.sh on both guest
#       binaries, runs host --selftest, runs short host --run smoke, and proves
#       EDEN_SOAK_BREAK=cpu and EDEN_SOAK_BREAK=rss both fail (rc=1).
#   --arch arm64 [--duration 600] [--warmup 30] [--interval 15]:
#       Nightly arm64 HVF headless desktop soak. Stages the arm64 probe and
#       LaunchDaemon runner, boots desktop via tools/qemu/eden-desktop.sh,
#       launches Pulse and Hex Fiend alongside cfprefsd, runs the idle soak,
#       and asserts FAILS=0, P2-LIVE-63-IDLE-SOAK-DONE, and 0 panics/crashes.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

SELF_TEST=0
DURATION=600
WARMUP=30
INTERVAL=15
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
        --warmup)
            [ "$#" -ge 2 ] || gate_die "--warmup requires seconds"
            WARMUP="$2"
            shift 2
            ;;
        --warmup=*)
            WARMUP="${1#--warmup=}"
            shift
            ;;
        --interval)
            [ "$#" -ge 2 ] || gate_die "--interval requires seconds"
            INTERVAL="$2"
            shift 2
            ;;
        --interval=*)
            INTERVAL="${1#--interval=}"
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
            echo "Usage: $0 [--host-only|--self-test] [--arch arm64] [--duration <sec>] [--warmup <sec>] [--interval <sec>]"
            exit 0
            ;;
        *)
            gate_die "Unknown argument: $1"
            ;;
    esac
done

if [ "$SELF_TEST" -eq 1 ]; then
    gate_init "P2-LIVE-63-idle-soak" --arch both --host-only
else
    gate_init "P2-LIVE-63-idle-soak" --arch "$ARCH_ARG"
fi

PROBE_SRC="$GATE_ROOT/tools/tests/unittests/desktop/p2_live63_idle_soak_probe.c"
LAUNCHER="$GATE_ROOT/tools/qemu/eden-desktop.sh"
[ -f "$PROBE_SRC" ] || gate_die "missing probe source: $PROBE_SRC"

TMP_RUN=$(mktemp -d "${TMPDIR:-/tmp}/eden-p2-live-63-soak.XXXXXX")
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

resolve_sdk() {
    _a="$1"
    gate_arch_vars "$_a"
    for _cand in \
        "$EDEN_SDK" \
        "$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk" \
        "$GATE_ROOT/out/${_a}-sdk" \
        "$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64-H10.sdk"; do
        if [ -f "$_cand/usr/include/runetype.h" ] && [ -f "$_cand/usr/include/mach/mach.h" ] && [ -f "$_cand/usr/include/machine/signal.h" ]; then
            printf '%s\n' "$_cand"
            return 0
        fi
    done
    gate_die "no EdenOS SDK with usr/include found for $_a"
}

compile_guest_probe() {
    _arch="$1"
    _out="$2"
    gate_arch_vars "$_arch"
    _sdk=$(resolve_sdk "$_arch")
    case "$_arch" in
        arm64)
            _tflags="--target=arm64-apple-macos11.0"
            ;;
        amd64)
            _tflags="--target=x86_64-apple-macos11.0 -march=penryn -mno-avx -mno-avx2 -mno-fma"
            ;;
        *)
            gate_die "unsupported guest arch: $_arch"
            ;;
    esac
    # shellcheck disable=SC2086
    nice -n 10 "$GATE_TC/usr/bin/clang" $_tflags --sysroot="$_sdk" \
        --ld-path="$GATE_TC/usr/bin/ld64" -O2 -std=c17 -Wall -Wextra -Werror \
        "$PROBE_SRC" -L"$EDEN_SYSROOT/usr/lib" -L"$EDEN_SYSROOT/usr/lib/system" -lSystem \
        -o "$_out" || gate_die "failed to compile $_arch probe (sdk=$_sdk)"
    gate_verify_bin "$_arch" "$_out"
}

if [ "$SELF_TEST" -eq 1 ]; then
    gate_info "Step 1: Compile probe for host macOS + EdenOS arm64 + amd64"
    HOST_CLANG=$(command -v clang || echo /usr/bin/clang)
    HOST_BIN="$TMP_RUN/p2_live63_idle_soak_probe_host"
    nice -n 10 "$HOST_CLANG" -O2 -std=c17 -Wall -Wextra -Werror \
        "$PROBE_SRC" -o "$HOST_BIN" || gate_die "failed to compile host probe"
    echo "CHECK probe-host-compile: PASS"

    compile_guest_probe arm64 "$TMP_RUN/p2_live63_idle_soak_probe_arm64"
    echo "CHECK probe-arm64-verify-bin: PASS"

    compile_guest_probe amd64 "$TMP_RUN/p2_live63_idle_soak_probe_amd64"
    echo "CHECK probe-amd64-verify-bin: PASS"

    gate_info "Step 2: Run verify-code.sh --asan on probe source"
    sh "$GATE_ROOT/tools/fleet/verify-code.sh" --asan "$PROBE_SRC" \
        || gate_die "verify-code.sh --asan failed"
    echo "CHECK probe-verify-code-asan: PASS"

    gate_info "Step 3: Run host --selftest"
    SELFTEST_OUT="$TMP_RUN/host-selftest.out"
    "$HOST_BIN" --selftest | tee "$SELFTEST_OUT"
    grep -q "^FAILS=0$" "$SELFTEST_OUT" || gate_die "host --selftest reported FAILS!=0"
    grep -q "^P2-LIVE-63-IDLE-SOAK-SELFTEST-DONE$" "$SELFTEST_OUT" \
        || gate_die "host --selftest missing done marker"
    echo "CHECK probe-host-selftest: PASS"

    gate_info "Step 4: Run short host --run smoke + fault-injection negative tests"
    CRASH_DIR="$TMP_RUN/crashes"
    mkdir -p "$CRASH_DIR"

    CLEAN_OUT="$TMP_RUN/host-run-clean.out"
    "$HOST_BIN" --run --duration 2 --warmup 0 --interval 1 --procs self \
        --max-cpu 100.0 --max-rss-kb 4096 --crash-dir "$CRASH_DIR" | tee "$CLEAN_OUT"
    grep -q "^FAILS=0$" "$CLEAN_OUT" || gate_die "host clean --run reported FAILS!=0"
    grep -q "^P2-LIVE-63-IDLE-SOAK-DONE$" "$CLEAN_OUT" \
        || gate_die "host clean --run missing done marker"
    echo "CHECK probe-host-run-clean: PASS"

    CPU_BREAK_OUT="$TMP_RUN/host-break-cpu.out"
    CPU_BREAK_RC=0
    EDEN_SOAK_BREAK=cpu "$HOST_BIN" --run --duration 2 --warmup 0 --interval 1 \
        --procs self --max-cpu 2.0 --max-rss-kb 4096 --crash-dir "$CRASH_DIR" \
        >"$CPU_BREAK_OUT" 2>&1 || CPU_BREAK_RC=$?
    cat "$CPU_BREAK_OUT"
    [ "$CPU_BREAK_RC" -eq 1 ] || gate_die "EDEN_SOAK_BREAK=cpu expected rc=1, got rc=$CPU_BREAK_RC"
    grep -q "^CHECK idle-cpu: FAIL" "$CPU_BREAK_OUT" \
        || gate_die "EDEN_SOAK_BREAK=cpu did not fail idle-cpu check"
    echo "CHECK fault-inject-cpu-fail: PASS rc=$CPU_BREAK_RC"

    RSS_BREAK_OUT="$TMP_RUN/host-break-rss.out"
    RSS_BREAK_RC=0
    EDEN_SOAK_BREAK=rss "$HOST_BIN" --run --duration 2 --warmup 0 --interval 1 \
        --procs self --max-cpu 100.0 --max-rss-kb 4096 --crash-dir "$CRASH_DIR" \
        >"$RSS_BREAK_OUT" 2>&1 || RSS_BREAK_RC=$?
    cat "$RSS_BREAK_OUT"
    [ "$RSS_BREAK_RC" -eq 1 ] || gate_die "EDEN_SOAK_BREAK=rss expected rc=1, got rc=$RSS_BREAK_RC"
    grep -q "^CHECK proc-self: FAIL" "$RSS_BREAK_OUT" \
        || gate_die "EDEN_SOAK_BREAK=rss did not fail proc-self check"
    echo "CHECK fault-inject-rss-fail: PASS rc=$RSS_BREAK_RC"

    SIGINT_OUT="$TMP_RUN/host-break-sigterm.out"
    "$HOST_BIN" --run --duration 20 --warmup 0 --interval 1 \
        --procs self --max-cpu 100.0 --max-rss-kb 4096 --crash-dir "$CRASH_DIR" \
        >"$SIGINT_OUT" 2>&1 &
    _spid=$!
    sleep 1
    kill -TERM "$_spid" 2>/dev/null || true
    SIGINT_RC=0
    wait "$_spid" || SIGINT_RC=$?
    cat "$SIGINT_OUT"
    [ "$SIGINT_RC" -eq 1 ] || gate_die "SIGTERM incomplete soak expected rc=1, got rc=$SIGINT_RC"
    grep -q "^CHECK soak-complete: FAIL" "$SIGINT_OUT" \
        || gate_die "SIGTERM incomplete soak did not fail soak-complete check"
    echo "CHECK fault-inject-incomplete-soak-fail: PASS rc=$SIGINT_RC"

    echo "CHECK p2-live-63-idle-soak-host-only: PASS"
    gate_info "PASS"
    exit 0
fi

[ "$GATE_ARCHES" = "arm64" ] || gate_die "live idle soak gate runs on --arch arm64 only (got: $GATE_ARCHES)"
[ -f "$LAUNCHER" ] || gate_die "missing launcher: $LAUNCHER"
HEX_FIEND_SRC="$GATE_BUILD/app-corpus/apps/hex-fiend/Hex Fiend.app"
[ -x "$HEX_FIEND_SRC/Contents/MacOS/Hex Fiend" ] \
    || gate_die "missing Hex Fiend.app executable at $HEX_FIEND_SRC"

gate_info "Step 1: Compile & verify arm64 idle soak probe"
PROBE_ARM="$TMP_RUN/p2-live63-idle-soak-probe"
compile_guest_probe arm64 "$PROBE_ARM"
echo "CHECK probe-arm64-verify-bin: PASS"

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
printf 'P2-LIVE-63-SOAK %s idle-soak\n' "$$" > "$GATE_COORD/bootslot.$SLOT/owner"

gate_arch_vars arm64
[ -f "$EDEN_SYSROOT/System/Library/Kernels/kernel" ] \
    || gate_die "missing bootable arm64 kernel in $EDEN_SYSROOT"

SERIAL_LOG="$TMP_RUN/serial.log"
QEMU_LOG="$TMP_RUN/qemu.log"
STAGE_SYSROOT="$TMP_RUN/stage-root"
IMG_DIR="$TMP_RUN/img"
EVIDENCE_LOG="${EDEN_P2_LIVE_63_SOAK_LOG:-$GATE_BUILD/evidence/p2-live-63-idle-soak-arm64.log}"

if ! cp -cR "$EDEN_SYSROOT" "$STAGE_SYSROOT" 2>/dev/null; then
    rm -rf "$STAGE_SYSROOT"
    mkdir -p "$STAGE_SYSROOT"
    cp -a "$EDEN_SYSROOT/." "$STAGE_SYSROOT/"
fi

mkdir -p "$STAGE_SYSROOT/usr/local/bin" "$STAGE_SYSROOT/System/Library/LaunchDaemons" "$STAGE_SYSROOT/Applications"
cp "$PROBE_ARM" "$STAGE_SYSROOT/usr/local/bin/p2-live63-idle-soak-probe"
chmod 755 "$STAGE_SYSROOT/usr/local/bin/p2-live63-idle-soak-probe"
rm -rf "$STAGE_SYSROOT/Applications/Hex Fiend.app"
if ! cp -cR "$HEX_FIEND_SRC" "$STAGE_SYSROOT/Applications/Hex Fiend.app" 2>/dev/null; then
    cp -a "$HEX_FIEND_SRC" "$STAGE_SYSROOT/Applications/Hex Fiend.app"
fi
[ -x "$STAGE_SYSROOT/Applications/Hex Fiend.app/Contents/MacOS/Hex Fiend" ] \
    || gate_die "failed to stage Hex Fiend.app into $STAGE_SYSROOT/Applications/"

cat > "$STAGE_SYSROOT/usr/local/bin/p2-live63-idle-soak-runner.sh" <<RUNNER
#!/bin/sh
set -u
_w=0
while [ "\$_w" -lt 90 ]; do
    if [ -f /tmp/loginwindow.ready ]; then
        break
    fi
    sleep 1
    _w=\$((_w + 1))
done
sleep 5

# Start Pulse and Hex Fiend alongside cfprefsd for the idle soak
if [ -x /System/Applications/Pulse.app/Contents/MacOS/Pulse ]; then
    /System/Applications/Pulse.app/Contents/MacOS/Pulse >/tmp/soak-pulse.log 2>&1 &
elif [ -x /Applications/Pulse.app/Contents/MacOS/Pulse ]; then
    /Applications/Pulse.app/Contents/MacOS/Pulse >/tmp/soak-pulse.log 2>&1 &
fi

if [ -x "/Applications/Hex Fiend.app/Contents/MacOS/Hex Fiend" ]; then
    "/Applications/Hex Fiend.app/Contents/MacOS/Hex Fiend" >/tmp/soak-hexfiend.log 2>&1 &
fi

sleep 10
/usr/local/bin/p2-live63-idle-soak-probe --run \
    --duration ${DURATION} --warmup ${WARMUP} --interval ${INTERVAL} \
    --max-cpu 2.0 --max-rss-kb 4096 \
    --procs "cfprefsd,Pulse,Hex Fiend" \
    --crash-dir /Library/Logs/DiagnosticReports
_rc=\$?
echo "P2_LIVE63_GUEST_RC=\$_rc"
exit "\$_rc"
RUNNER
chmod 755 "$STAGE_SYSROOT/usr/local/bin/p2-live63-idle-soak-runner.sh"

cat > "$STAGE_SYSROOT/System/Library/LaunchDaemons/org.edenos.p2-live63-idle-soak.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>Label</key>
	<string>org.edenos.p2-live63-idle-soak</string>
	<key>ProgramArguments</key>
	<array>
		<string>/bin/sh</string>
		<string>/usr/local/bin/p2-live63-idle-soak-runner.sh</string>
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

gate_info "Step 3: Boot arm64 HVF desktop and run ${DURATION}s idle soak"
EDEN_SYSROOT_ARM64="$STAGE_SYSROOT" \
sh "$LAUNCHER" --arch arm64 --autologin --headless --preset 1280x800 --hidpi 1 \
    --img-dir "$IMG_DIR" --serial-log "$SERIAL_LOG" \
    > "$QEMU_LOG" 2>&1 </dev/null &
QEMU_PID=$!

TIMEOUT_S=$((DURATION + WARMUP + 240))
ELAPSED=0
DONE=0
while [ "$ELAPSED" -lt "$TIMEOUT_S" ]; do
    if [ -f "$SERIAL_LOG" ] && grep -q "P2_LIVE63_GUEST_RC=" "$SERIAL_LOG"; then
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

[ "$DONE" -eq 1 ] || {
    [ -f "$QEMU_LOG" ] && tail -n 30 "$QEMU_LOG" >&2 || true
    gate_die "guest idle soak did not complete (elapsed=${ELAPSED}s/${TIMEOUT_S}s, log=$EVIDENCE_LOG)"
}
grep -q "P2-LIVE-63-IDLE-SOAK-DONE" "$SERIAL_LOG" \
    || gate_die "missing P2-LIVE-63-IDLE-SOAK-DONE marker (log=$EVIDENCE_LOG)"
grep -q "FAILS=0" "$SERIAL_LOG" \
    || gate_die "idle soak reported FAILS!=0 (log=$EVIDENCE_LOG)"
grep -q "P2_LIVE63_GUEST_RC=0" "$SERIAL_LOG" \
    || gate_die "guest runner exited non-zero (log=$EVIDENCE_LOG)"

gate_assert_serial_clean "$SERIAL_LOG"
echo "CHECK zero-panics-and-crashes: PASS"
echo "CHECK p2-live-63-idle-soak-arm64: PASS"
gate_info "PASS"
