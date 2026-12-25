#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-DESKTOP-hour-soak-gate.sh -- STAB-3 long-run arm64 HVF desktop soak gate.
#
# Boots the real EdenOS desktop in an arm64 HVF VM via tools/qemu/eden-desktop.sh
# and samples every 60s for --minutes <N> (default 60) over the serial console:
#   - RSS (KiB) of SkyLightServer, Dock, loginwindow, Atlas, Pulse
#   - Live SkyLight window count (total/onscreen)
#   - Zombie process count (ps axo pid,ppid,stat)
#   - Crash/panic markers (panic, SIGSEGV, EXC_*, .ips DiagnosticReports)
#
# Stated RSS growth bound:
#   MAX_RSS_GROWTH_KB=32768 (32 MiB combined growth across the 5 sampled
#   desktop processes from minute 0 to minute N, ~6.4 MiB/process or
#   ~546 KiB/min total). Accommodates one-time lazy glyph/image caches and
#   steady-state page-table growth while catching real unbounded memory leaks.
#
# Modes:
#   --self-check             Run built-in negative detector test (MUST FAIL).
#   --analyze <log>          Run the soak log detector on an existing log file.
#   --minutes <N>            Run live arm64 HVF desktop soak for N minutes (60).
#   --interval <sec>         Sampling interval in seconds (default: 60).
#   --max-rss-growth-kb <kb> Override total RSS growth bound in KiB (32768).
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

MINUTES=60
INTERVAL=60
MAX_RSS_GROWTH_KB="${EDEN_SOAK_MAX_RSS_GROWTH_KB:-32768}"
ARCH_ARG="arm64"
SELF_CHECK=0
ANALYZE_LOG=""

while [ "$#" -gt 0 ]; do
    case "$1" in
        --minutes) [ "$#" -ge 2 ] || gate_die "--minutes requires integer"; MINUTES="$2"; shift 2 ;;
        --minutes=*) MINUTES="${1#--minutes=}"; shift ;;
        --interval) [ "$#" -ge 2 ] || gate_die "--interval requires seconds"; INTERVAL="$2"; shift 2 ;;
        --interval=*) INTERVAL="${1#--interval=}"; shift ;;
        --max-rss-growth-kb) [ "$#" -ge 2 ] || gate_die "--max-rss-growth-kb requires KiB"; MAX_RSS_GROWTH_KB="$2"; shift 2 ;;
        --max-rss-growth-kb=*) MAX_RSS_GROWTH_KB="${1#--max-rss-growth-kb=}"; shift ;;
        --arch) [ "$#" -ge 2 ] || gate_die "--arch requires arm64"; ARCH_ARG="$2"; shift 2 ;;
        --arch=*) ARCH_ARG="${1#--arch=}"; shift ;;
        --self-check) SELF_CHECK=1; shift ;;
        --analyze) [ "$#" -ge 2 ] || gate_die "--analyze requires path"; ANALYZE_LOG="$2"; shift 2 ;;
        --analyze=*) ANALYZE_LOG="${1#--analyze=}"; shift ;;
        -h|--help)
            echo "Usage: $0 [--minutes <N>] [--interval <sec>] [--max-rss-growth-kb <kb>] [--self-check] [--analyze <log>]"
            exit 0 ;;
        *) gate_die "Unknown argument: $1" ;;
    esac
done

case "$MINUTES" in ''|*[!0-9]*) gate_die "invalid --minutes: $MINUTES" ;; esac
case "$INTERVAL" in ''|*[!0-9]*) gate_die "invalid --interval: $INTERVAL" ;; esac
case "$MAX_RSS_GROWTH_KB" in ''|*[!0-9]*) gate_die "invalid --max-rss-growth-kb: $MAX_RSS_GROWTH_KB" ;; esac
[ "$ARCH_ARG" = "arm64" ] || gate_die "STAB-3 desktop hour soak runs on --arch arm64 only (got: $ARCH_ARG)"

if [ "$SELF_CHECK" -eq 1 ] || [ -n "$ANALYZE_LOG" ]; then
    GATE_REQUIRE_TC=0 gate_init "STAB-3-desktop-hour-soak" --arch arm64 --host-only
else
    gate_init "STAB-3-desktop-hour-soak" --arch arm64
fi

TMP_RUN=$(mktemp -d "${TMPDIR:-/tmp}/eden-stab3-hour-soak.XXXXXX")
SLOT=""

cleanup() {
    _rc=$?
    [ -z "$SLOT" ] || rm -rf "${GATE_COORD:?}/bootslot.${SLOT:?}"
    rm -rf "${TMP_RUN:?}"
    exit "$_rc"
}
trap cleanup EXIT INT TERM HUP

analyze_soak_log() {
    _log="$1"
    [ -f "$_log" ] || gate_die "soak log missing: $_log"
    /usr/bin/python3 - "$_log" "$MAX_RSS_GROWTH_KB" <<'PY'
import re, sys

log_path, max_growth_kb = sys.argv[1], int(sys.argv[2])
lines = open(log_path, "r", encoding="utf-8", errors="replace").read().splitlines()
crash_re = re.compile(
    r"(panic\(|panic\(cpu|Kernel Panic|Debugger called|SIGSEGV|SIGABRT|SIGBUS|"
    r"EXC_BAD_ACCESS|EXC_BAD_INSTRUCTION|EXC_CRASH|EDEN-FATAL|EDEN_ASSERT_FAIL)"
)
crash_hits, ips_hits, zombie_hits, samples, alive_ok = [], [], [], [], False

for idx, raw in enumerate(lines, 1):
    line = raw.strip()
    if not line:
        continue
    if crash_re.search(line) and not line.startswith("CHECK "):
        crash_hits.append(f"L{idx}: {line[:160]}")
    if re.search(r"\bSOAK_IPS_FILE\b", line) or (
        ".ips" in line and not line.startswith("CHECK ") and "DiagnosticReports/*.ips" not in line
    ):
        ips_hits.append(f"L{idx}: {line[:160]}")
    if line.startswith("SOAK_SAMPLE "):
        kv = dict(re.findall(r"([A-Za-z0-9_]+)=([0-9/-]+)", line))
        if "min" in kv and "total_rss_kb" in kv:
            samples.append(kv)
        if int(kv.get("zombies", "0")) > 0:
            zombie_hits.append(f"L{idx}: zombies={kv['zombies']} ({line[:140]})")
        if int(kv.get("ips", "0")) > 0:
            ips_hits.append(f"L{idx}: ips={kv['ips']} ({line[:140]})")
    elif line.startswith("SOAK_PS_ZOMBIE "):
        zombie_hits.append(f"L{idx}: {line[:140]}")
    elif re.match(r"^\d+\s+\d+\s+\S*Z\S*(\s|$)", line):
        zombie_hits.append(f"L{idx}: ps-zombie-row: {line[:140]}")
    elif re.match(r"^\S+\s+\d+\s+\S+\s+\S+\s+\S+\s+\S+\s+\S+\s+\S*Z\S*(\s|$)", line):
        zombie_hits.append(f"L{idx}: ps-aux-zombie-row: {line[:140]}")
    if line.startswith("SOAK_FINAL_ALIVE_OK"):
        alive_ok = True

fails = 0
if crash_hits or ips_hits:
    print(f"CHECK crash-markers: FAIL (crashes={len(crash_hits)} ips={len(ips_hits)})")
    for h in (crash_hits + ips_hits)[:10]:
        print(f"  HIT {h}")
    fails += 1
else:
    print("CHECK crash-markers: PASS (0 panics/SIGSEGV/.ips)")

if zombie_hits:
    print(f"CHECK zero-zombies: FAIL (hits={len(zombie_hits)})")
    for h in zombie_hits[:10]:
        print(f"  HIT {h}")
    fails += 1
else:
    print("CHECK zero-zombies: PASS (0 zombies across all samples)")

if not samples:
    print("CHECK rss-growth: FAIL (0 SOAK_SAMPLE rows parsed)")
    fails += 1
else:
    first, last = samples[0], samples[-1]
    t0, tn = int(first["total_rss_kb"]), int(last["total_rss_kb"])
    peak = max(int(s["total_rss_kb"]) for s in samples)
    growth, peak_growth = tn - t0, peak - t0
    print(f"SOAK_RSS_SUMMARY samples={len(samples)} first_min={first['min']} last_min={last['min']} "
          f"initial_kb={t0} final_kb={tn} peak_kb={peak} growth_kb={growth} "
          f"peak_growth_kb={peak_growth} bound_kb={max_growth_kb}")
    if growth <= max_growth_kb:
        print(f"CHECK rss-growth: PASS (growth_kb={growth} <= bound_kb={max_growth_kb})")
    else:
        print(f"CHECK rss-growth: FAIL (growth_kb={growth} > bound_kb={max_growth_kb})")
        fails += 1

if alive_ok:
    print("CHECK serial-alive: PASS (final serial command answered)")
else:
    print("CHECK serial-alive: FAIL (missing SOAK_FINAL_ALIVE_OK)")
    fails += 1

print(f"STAB3_DETECTOR_FAILS={fails}")
sys.exit(0 if fails == 0 else 1)
PY
}

if [ "$SELF_CHECK" -eq 1 ]; then
    gate_info "Negative self-check: planted panic(cpu) + Z zombie row (expected FAIL)"
    PLANTED_LOG="$TMP_RUN/planted-soak.log"
    cat > "$PLANTED_LOG" <<'PLANTED'
SOAK_SAMPLE min=0 total_rss_kb=42000 SkyLightServer=18000 Dock=6000 loginwindow=5000 Atlas=7000 Pulse=6000 windows=4/4 zombies=0 ips=0
panic(cpu 0 caller 0xfffffe0012345678): planted STAB-3 self-check kernel panic
4321 1 Z+
SOAK_SAMPLE min=1 total_rss_kb=42500 SkyLightServer=18200 Dock=6100 loginwindow=5000 Atlas=7100 Pulse=6100 windows=4/4 zombies=1 ips=0
SOAK_FINAL_ALIVE_OK min=1
PLANTED
    if analyze_soak_log "$PLANTED_LOG"; then
        gate_die "self-check unexpectedly PASSED on planted panic/zombie log"
    fi
    echo "CHECK negative-self-check: FAIL (expected negative-test failure)"
    exit 1
fi

if [ -n "$ANALYZE_LOG" ]; then
    analyze_soak_log "$ANALYZE_LOG"
    exit $?
fi

if [ -f "$GATE_BUILD/gui-gate/paused" ]; then
    gate_info "gui-gate/paused present; running --build-only check and reporting"
    sh -n "$0"
    echo "CHECK gui-gate-paused: SKIP-VM (paused marker present at $GATE_BUILD/gui-gate/paused)"
    exit 0
fi

LAUNCHER="$GATE_ROOT/tools/qemu/eden-desktop.sh"
[ -f "$LAUNCHER" ] || gate_die "missing desktop launcher: $LAUNCHER"
gate_arch_vars arm64
[ -f "$EDEN_SYSROOT/System/Library/Kernels/kernel" ] || gate_die "missing arm64 kernel in $EDEN_SYSROOT"

gate_info "Step 1: Compile & verify arm64 window-count helper"
WINCOUNT_BIN="$TMP_RUN/stab3-wincount"
_sdk="$EDEN_SDK"
[ -d "$_sdk" ] || _sdk="$GATE_BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
cat > "$TMP_RUN/stab3_wincount.c" <<'CSRC'
#include <stdio.h>
extern int SLSMainConnectionID(void);
extern int SLSGetWindowCount(int cid, int target_cid, int *out_count);
extern int SLSGetOnScreenWindowCount(int cid, int target_cid, int *out_count);
int main(void) {
    int cid = SLSMainConnectionID(), total = -1, onscreen = -1;
    SLSGetWindowCount(cid, 0, &total);
    SLSGetOnScreenWindowCount(cid, 0, &onscreen);
    printf("%d/%d\n", total, onscreen);
    return 0;
}
CSRC
unset MACOSX_DEPLOYMENT_TARGET
nice -n 10 "$GATE_TC/usr/bin/clang" --target=aarch64-apple-darwin19 -O2 \
    -Wno-incompatible-sysroot --sysroot="$_sdk" -mmacos-version-min=11.0 \
    --ld-path="$GATE_TC/usr/bin/ld64" -F"$EDEN_SYSROOT/System/Library/Frameworks" \
    -L"$EDEN_SYSROOT/usr/lib" -L"$_sdk/usr/lib" \
    -o "$WINCOUNT_BIN" "$TMP_RUN/stab3_wincount.c" -framework SkyLight -lSystem \
    || gate_die "failed to compile arm64 stab3-wincount helper"
gate_verify_bin arm64 "$WINCOUNT_BIN"

gate_info "Step 2: Acquire boot slot and stage isolated arm64 desktop root"
_tries=0
while [ -z "$SLOT" ]; do
    for _i in ${BOOT_SLOTS:-1 2}; do
        _d="$GATE_COORD/bootslot.$_i"
        if mkdir "$_d" 2>/dev/null; then
            SLOT="$_i"
            break
        fi
        _o=$(awk '{print $2; exit}' "$_d/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && rm -rf "$_d"
    done
    [ -n "$SLOT" ] || {
        _tries=$((_tries + 1))
        [ "$_tries" -lt 300 ] || gate_die "timed out waiting for boot slot"
        sleep 2
    }
done
printf 'STAB-3-SOAK %s desktop-hour-soak\n' "$$" > "$GATE_COORD/bootslot.$SLOT/owner"

STAGE_SYSROOT="$TMP_RUN/stage-root"
IMG_DIR="$TMP_RUN/img"
SERIAL_LOG="$TMP_RUN/serial.log"
QEMU_LOG="$TMP_RUN/qemu.log"
EVIDENCE_LOG="${EDEN_STAB3_SOAK_LOG:-$GATE_BUILD/evidence/stab-3-hour-soak-after.log}"

if ! cp -cR "$EDEN_SYSROOT" "$STAGE_SYSROOT" 2>/dev/null; then
    rm -rf "$STAGE_SYSROOT"; mkdir -p "$STAGE_SYSROOT"
    cp -a "$EDEN_SYSROOT/." "$STAGE_SYSROOT/"
fi

mkdir -p "$STAGE_SYSROOT/usr/local/bin"
cp "$WINCOUNT_BIN" "$STAGE_SYSROOT/usr/local/bin/stab3-wincount"
chmod 755 "$STAGE_SYSROOT/usr/local/bin/stab3-wincount"

cat > "$STAGE_SYSROOT/usr/local/bin/stab3-sample.sh" <<'SAMPLE'
#!/bin/sh
set -u
MIN="${1:-0}"
PS_RSS=$(ps axo pid,rss,comm 2>/dev/null || true)
get_rss() {
    printf '%s\n' "$PS_RSS" | awk -v n="$1" '
        NR > 1 { c = $3; sub(/^.*\//, "", c); if (c == n) sum += $2 }
        END { printf "%d", sum + 0 }
    '
}
R_SL=$(get_rss "SkyLightServer")
R_DK=$(get_rss "Dock")
R_LW=$(get_rss "loginwindow")
R_AT=$(get_rss "Atlas")
R_PL=$(get_rss "Pulse")
TOT=$((R_SL + R_DK + R_LW + R_AT + R_PL))
WIN=$(/usr/local/bin/stab3-wincount 2>/dev/null || echo "-1/-1")
Z_ROWS=$(ps axo pid,ppid,stat 2>/dev/null | awk 'NR > 1 && ($3 ~ /Z/ || $8 ~ /Z/) { print }')
if [ -n "$Z_ROWS" ]; then
    Z_CNT=$(printf '%s\n' "$Z_ROWS" | wc -l | tr -d ' ')
    printf '%s\n' "$Z_ROWS" | while IFS= read -r _zr; do echo "SOAK_PS_ZOMBIE $_zr"; done
else
    Z_CNT=0
fi
IPS_CNT=0
for _f in /Library/Logs/DiagnosticReports/*.ips /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash; do
    [ -f "$_f" ] || continue
    IPS_CNT=$((IPS_CNT + 1))
    echo "SOAK_IPS_FILE $_f"
done
echo "SOAK_SAMPLE min=$MIN total_rss_kb=$TOT SkyLightServer=$R_SL Dock=$R_DK loginwindow=$R_LW Atlas=$R_AT Pulse=$R_PL windows=$WIN zombies=$Z_CNT ips=$IPS_CNT"
SAMPLE
chmod 755 "$STAGE_SYSROOT/usr/local/bin/stab3-sample.sh"

gate_info "Step 3: Boot arm64 HVF desktop and run ${MINUTES}m soak (interval=${INTERVAL}s)"
EDEN_SYSROOT_ARM64="$STAGE_SYSROOT" \
/usr/bin/python3 - "$LAUNCHER" "$IMG_DIR" "$SERIAL_LOG" "$QEMU_LOG" "$MINUTES" "$INTERVAL" <<'PY'
import os, signal, subprocess, sys, time

launcher, img_dir, serial_log, qemu_log = sys.argv[1:5]
minutes, interval = int(sys.argv[5]), int(sys.argv[6])
cmd = [
    "sh", launcher, "--arch", "arm64", "--autologin", "--headless",
    "--preset", "1280x800", "--hidpi", "1", "--img-dir", img_dir, "--serial-log", serial_log,
]
qlog_f = open(qemu_log, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=qlog_f, stderr=subprocess.STDOUT, start_new_session=True)

def read_serial():
    try:
        return open(serial_log, "r", encoding="utf-8", errors="replace").read()
    except OSError:
        return ""

def send(line):
    proc.stdin.write((line + "\n").encode("utf-8"))
    proc.stdin.flush()

def wait_for(token, timeout_s, start_pos=0):
    deadline = time.monotonic() + timeout_s
    while time.monotonic() < deadline:
        if proc.poll() is not None:
            return False, read_serial()
        txt = read_serial()
        if token in txt[start_pos:]:
            return True, txt
        time.sleep(0.5)
    return False, read_serial()

rc = 1
try:
    ok, txt = wait_for("login:", 240)
    if not ok:
        sys.stderr.write("STAB-3: timed out waiting for serial login prompt\n")
        sys.exit(1)
    pos = len(txt)
    send("root")
    time.sleep(2.0)
    send("printf 'STAB3_SHELL_%s\\n' OK")
    ok, txt = wait_for("STAB3_SHELL_OK", 45, pos)
    if not ok:
        sys.stderr.write("STAB-3: serial shell did not respond after login\n")
        sys.exit(1)

    pos = len(txt)
    send("w=0; while [ $w -lt 90 ] && [ ! -f /tmp/loginwindow.ready ]; do sleep 1; w=$((w+1)); done; "
         "if ! ps axo comm | grep -qx Atlas; then "
         "[ -x /System/Library/CoreServices/Atlas.app/Contents/MacOS/Atlas ] && "
         "/System/Library/CoreServices/Atlas.app/Contents/MacOS/Atlas >/tmp/soak-atlas.log 2>&1 & fi; "
         "if ! ps axo comm | grep -qx Pulse; then "
         "[ -x /System/Applications/Pulse.app/Contents/MacOS/Pulse ] && "
         "/System/Applications/Pulse.app/Contents/MacOS/Pulse >/tmp/soak-pulse.log 2>&1 & fi; "
         "sleep 5; printf 'STAB3_DESKTOP_%s\\n' READY")
    ok, txt = wait_for("STAB3_DESKTOP_READY", 150, pos)
    if not ok:
        sys.stderr.write("STAB-3: desktop did not reach ready state\n")
        sys.exit(1)

    for m in range(0, minutes + 1):
        pos = len(read_serial())
        send(f"sh /usr/local/bin/stab3-sample.sh {m}")
        ok, txt = wait_for(f"SOAK_SAMPLE min={m} ", 45, pos)
        if not ok:
            sys.stderr.write(f"STAB-3: missing SOAK_SAMPLE for minute {m}\n")
            break
        chunk = txt[pos:]
        rw = ""
        for cl in reversed(chunk.splitlines()):
            if "remaining_wins=" in cl:
                for tok in cl.split():
                    if tok.startswith("remaining_wins="):
                        rw = " sky_windows=" + tok.split("=", 1)[1]
                        break
                break
        for line in reversed(chunk.splitlines()):
            if f"SOAK_SAMPLE min={m} " in line:
                print(line.strip() + rw, flush=True)
                break
        if "panic(" in txt or "Kernel Panic" in txt:
            sys.stderr.write(f"STAB-3: kernel panic detected at minute {m}; stopping early\n")
            break
        if m < minutes:
            t_end = time.monotonic() + interval
            while time.monotonic() < t_end:
                if proc.poll() is not None:
                    sys.stderr.write(f"STAB-3: QEMU exited early before minute {m + 1}\n")
                    break
                time.sleep(min(2.0, max(0.1, t_end - time.monotonic())))
            if proc.poll() is not None:
                break

    if proc.poll() is None:
        pos = len(read_serial())
        send(f"uname -a && printf 'SOAK_FINAL_%s min={minutes}\\n' ALIVE_OK")
        wait_for(f"SOAK_FINAL_ALIVE_OK min={minutes}", 30, pos)
    rc = 0
finally:
    for sig in (signal.SIGTERM, signal.SIGKILL):
        try:
            os.killpg(proc.pid, sig)
        except OSError:
            pass
        try:
            proc.wait(timeout=8)
            break
        except subprocess.TimeoutExpired:
            pass
    qlog_f.close()
sys.exit(rc)
PY

mkdir -p "$(dirname "$EVIDENCE_LOG")"
SUMMARY_OUT="$TMP_RUN/summary.out"
ANALYZE_RC=0
analyze_soak_log "$SERIAL_LOG" | tee "$SUMMARY_OUT" || ANALYZE_RC=$?

{
    echo "=== STAB-3 DESKTOP HOUR SOAK EVIDENCE (minutes=$MINUTES interval=${INTERVAL}s bound_kb=$MAX_RSS_GROWTH_KB) ==="
    cat "$SUMMARY_OUT"
    echo "=== SAMPLED ROWS ==="
    grep -E "^SOAK_SAMPLE |^SOAK_PS_ZOMBIE |^SOAK_IPS_FILE |^SOAK_FINAL_ALIVE_OK" "$SERIAL_LOG" || true
    echo "=== SERIAL LOG TAIL (last 80 lines) ==="
    tail -n 80 "$SERIAL_LOG" || true
} > "$EVIDENCE_LOG"

[ "$ANALYZE_RC" -eq 0 ] || gate_die "STAB-3 desktop hour soak FAILED (see $EVIDENCE_LOG)"
gate_assert_serial_clean "$SERIAL_LOG"
echo "CHECK stab-3-desktop-hour-soak-arm64: PASS"
gate_info "PASS"
