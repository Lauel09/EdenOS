#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P0-LIVE-21-network-boot-gate.sh -- Host-first reference + cold desktop boot
# verification gate for P0-LIVE-21 (automatic link-up, real BPF/DHCP lease,
# DNS resolution, and unmodified /usr/bin/curl HTTPS on cold desktop boot).
#
# Usage:
#   sh tools/tests/HB-P0-LIVE-21-network-boot-gate.sh [--arch arm64|amd64|both] [--host-only]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"
gate_init "P0-LIVE-21-network-boot" "$@"

TARGET_URL="https://example.com"
TARGET_HOST="example.com"
FAILS=0

check_pass() {
    printf 'CHECK %s: PASS (%s)\n' "$1" "$2"
}

check_fail() {
    printf 'CHECK %s: FAIL (%s)\n' "$1" "$2" >&2
    FAILS=$((FAILS + 1))
}

# --------------------------------------------------------------------------
# 1. Source, plist & binary hygiene checks
# --------------------------------------------------------------------------
gate_info "Source, plist & binary hygiene"

if grep -q "QEMU_BOOTSTRAP" "$GATE_ROOT/SysApps/ipconfigd/eden-ipconfigd.c"; then
    check_fail "source.no_qemu_bootstrap" "QEMU_BOOTSTRAP still present in eden-ipconfigd.c"
else
    check_pass "source.no_qemu_bootstrap" "removed"
fi

if /usr/bin/python3 - "$GATE_ROOT/SystemLibrary/LaunchDaemons/org.eden.ipconfigd.plist" <<'PY'
import plistlib, sys
with open(sys.argv[1], "rb") as f:
    d = plistlib.load(f)
sys.exit(0 if d.get("RunAtLoad") is True and d.get("KeepAlive") is True else 1)
PY
then
    check_pass "plist.ipconfigd_run_at_load" "RunAtLoad=true KeepAlive=true"
else
    check_fail "plist.ipconfigd_run_at_load" "org.eden.ipconfigd.plist must have RunAtLoad=true KeepAlive=true"
fi

for _arch in $GATE_ARCHES; do
    gate_arch_vars "$_arch"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/usr/libexec/eden-ipconfigd"
    check_pass "hygiene.${_arch}.eden_ipconfigd" "0 leaks, 0 AVX"
done

# --------------------------------------------------------------------------
# 2. Host macOS reference checks (exact same checks as guest)
# --------------------------------------------------------------------------
gate_info "Host macOS reference network checks"

HOST_IP=$(ifconfig -a 2>/dev/null | awk '/^[a-z]/{iface=$1} /inet / && $2 != "127.0.0.1" && iface ~ /^en/{print $2; exit}' || true)
if [ -n "$HOST_IP" ]; then
    check_pass "host.non_loopback_ipv4" "$HOST_IP"
else
    check_fail "host.non_loopback_ipv4" "no non-loopback IPv4 on host en*"
fi

HOST_DNS=$(dscacheutil -q host -a name "$TARGET_HOST" 2>/dev/null | awk '/^ip_address:/{print $2; exit}' || true)
if [ -n "$HOST_DNS" ]; then
    check_pass "host.dns_resolve" "$TARGET_HOST -> $HOST_DNS"
else
    check_fail "host.dns_resolve" "dscacheutil failed to resolve $TARGET_HOST"
fi

HOST_HTTP=$(/usr/bin/curl -fsSI --max-time 20 "$TARGET_URL" 2>/dev/null | awk 'NR==1{print $2}' || true)
if [ "$HOST_HTTP" = "200" ]; then
    check_pass "host.curl_https_200" "HTTP $HOST_HTTP ($TARGET_URL)"
else
    check_fail "host.curl_https_200" "expected HTTP 200 from $TARGET_URL, got '${HOST_HTTP:-none}'"
fi

if [ "$FAILS" -ne 0 ]; then
    gate_die "Host reference or hygiene checks failed (FAILS=$FAILS)"
fi

if [ "$GATE_HOST_ONLY" -eq 1 ]; then
    echo "CHECK overall: PASS (host-only, FAILS=0)"
    echo "GATE-OK"
    exit 0
fi

# --------------------------------------------------------------------------
# 3. Cold desktop boot verification (eden-desktop.sh --autologin --headless)
# --------------------------------------------------------------------------
run_cold_desktop_gate() {
    _arch="$1"
    _out="$GATE_OUT/$_arch"
    _img_dir="$_out/img"
    _serial="$_out/serial.log"
    _qlog="$_out/qemu.log"
    mkdir -p "$_out" "$_img_dir"
    rm -f "$_serial" "$_qlog"

    gate_info "[$_arch] Preparing cold desktop image via eden-desktop.sh --autologin"
    gate_acquire_lock
    sh "$GATE_ROOT/tools/qemu/eden-desktop.sh" \
        --arch "$_arch" --autologin --headless --no-audio \
        --img-dir "$_img_dir" --prepare-img > "$_out/prepare.log" 2>&1 || {
        tail -n 40 "$_out/prepare.log" >&2 || true
        gate_release_lock
        gate_die "[$_arch] eden-desktop.sh --prepare-img failed"
    }
    gate_release_lock

    gate_info "[$_arch] Cold-booting desktop VM (eden-desktop.sh --arch $_arch --autologin --headless)"
    python3 - "$_arch" "$GATE_ROOT/tools/qemu/eden-desktop.sh" "$_img_dir" "$_serial" "$_qlog" "$TARGET_HOST" "$TARGET_URL" <<'PYEOF'
import atexit, os, select, signal, subprocess, sys, time

arch, desktop_sh, img_dir, serial_path, qlog_path, target_host, target_url = sys.argv[1:8]

guest_cmd = f"""
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
GFAILS=0
echo "=== P0-LIVE-21-GUEST-START ==="
w=0
EN_IF=""
EN_IP=""
while [ "$w" -lt 40 ]; do
    EN_IF=$(ifconfig -a 2>/dev/null | awk '/^en[0-9]+:/{{sub(/:$/,"",$1); iface=$1}} /inet / && $2 != "127.0.0.1" && iface != ""{{print iface; exit}}')
    EN_IP=$(ifconfig -a 2>/dev/null | awk '/^en[0-9]+:/{{sub(/:$/,"",$1); iface=$1}} /inet / && $2 != "127.0.0.1" && iface != ""{{print $2; exit}}')
    if [ -n "$EN_IP" ] && grep -q '^nameserver ' /etc/resolv.conf 2>/dev/null; then
        break
    fi
    sleep 0.5
    w=$((w + 1))
done

echo "--- ifconfig -a ---"
ifconfig -a 2>/dev/null || true
echo "--- /etc/resolv.conf ---"
cat /etc/resolv.conf 2>/dev/null || true

if ps -axo args 2>/dev/null | grep -v grep | grep -q "/usr/libexec/eden-ipconfigd"; then
    echo "CHECK guest.eden_ipconfigd_running: PASS"
else
    echo "CHECK guest.eden_ipconfigd_running: FAIL"
    GFAILS=$((GFAILS + 1))
fi

if [ -n "$EN_IF" ] && [ -n "$EN_IP" ]; then
    FLAGS=$(ifconfig "$EN_IF" 2>/dev/null | head -n 1 || true)
    if echo "$FLAGS" | grep -q "UP" && echo "$FLAGS" | grep -q "RUNNING"; then
        echo "CHECK guest.en_up_dhcp_ipv4: PASS ($EN_IF=$EN_IP)"
    else
        echo "CHECK guest.en_up_dhcp_ipv4: FAIL ($EN_IF flags=$FLAGS)"
        GFAILS=$((GFAILS + 1))
    fi
else
    echo "CHECK guest.en_up_dhcp_ipv4: FAIL (no active en* IPv4 lease)"
    GFAILS=$((GFAILS + 1))
fi

NS=$(awk '/^nameserver /{{print $2; exit}}' /etc/resolv.conf 2>/dev/null || true)
if [ -n "$NS" ]; then
    echo "CHECK guest.resolv_conf: PASS (nameserver=$NS)"
else
    echo "CHECK guest.resolv_conf: FAIL (missing nameserver)"
    GFAILS=$((GFAILS + 1))
fi

GDNS=$(dscacheutil -q host -a name {target_host} 2>/dev/null | awk '/^ip_address:/{{print $2; exit}}' || true)
if [ -n "$GDNS" ]; then
    echo "CHECK guest.dns_resolve: PASS ({target_host} -> $GDNS)"
else
    echo "CHECK guest.dns_resolve: FAIL (dscacheutil failed for {target_host})"
    GFAILS=$((GFAILS + 1))
fi

GHTTP=$(/usr/bin/curl -fsSI --max-time 25 {target_url} 2>/dev/null | awk 'NR==1{{print $2}}' || true)
if [ "$GHTTP" = "200" ]; then
    echo "CHECK guest.curl_https_200: PASS (HTTP $GHTTP {target_url})"
else
    echo "CHECK guest.curl_https_200: FAIL (got '${{GHTTP:-none}}')"
    /usr/bin/curl -vI --max-time 15 {target_url} 2>&1 | head -n 25 || true
    GFAILS=$((GFAILS + 1))
fi

SC_V4=$(/usr/sbin/scutil --show State:/Network/Global/IPv4 2>/dev/null || true)
if echo "$SC_V4" | grep -q "PrimaryInterface"; then
    echo "CHECK guest.configd_global_ipv4: PASS"
else
    echo "CHECK guest.configd_global_ipv4: FAIL (State:/Network/Global/IPv4 missing)"
    GFAILS=$((GFAILS + 1))
fi

CRASHES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
if [ "$CRASHES" = "0" ]; then
    echo "CHECK guest.crash_reports: PASS (0)"
else
    echo "CHECK guest.crash_reports: FAIL ($CRASHES)"
    GFAILS=$((GFAILS + 1))
fi

echo "P0-LIVE-21-GUEST FAILS=$GFAILS"
if [ "$GFAILS" -eq 0 ]; then
    printf 'P0-LIVE-21-GUEST-%s\n' OK
else
    printf 'P0-LIVE-21-GUEST-%s\n' FAIL
fi
""".strip()

argv = [
    "sh", desktop_sh,
    "--arch", arch,
    "--autologin",
    "--headless",
    "--no-audio",
    "--reuse-img",
    "--img-dir", img_dir,
]

ser = open(serial_path, "wb", buffering=0)
qlog = open(qlog_path, "wb", buffering=0)
# A killed gate must not orphan QEMU (it runs in its own session): turn
# TERM/HUP into a normal exit so cleanup runs, with a group kill as backstop.
for _s in (signal.SIGTERM, signal.SIGHUP):
    signal.signal(_s, lambda *_: sys.exit(143))
p = subprocess.Popen(
    argv,
    stdin=subprocess.PIPE,
    stdout=subprocess.PIPE,
    stderr=qlog,
    bufsize=0,
    start_new_session=True,
)
atexit.register(lambda: p.poll() is None and os.killpg(p.pid, signal.SIGKILL))

buf = bytearray()
sent_login = False
shell_ready = False
sent_cmd = False
timeout_s = 240 if arch == "arm64" else 480
t0 = time.time()

try:
    while time.time() - t0 < timeout_s:
        if p.poll() is not None:
            break
        r, _, _ = select.select([p.stdout], [], [], 0.25)
        if r:
            ch = os.read(p.stdout.fileno(), 4096)
            if not ch:
                break
            ser.write(ch)
            buf.extend(ch)
            txt = buf.decode("utf-8", "replace")
            if not sent_login and "login:" in txt:
                p.stdin.write(b"root\n")
                p.stdin.flush()
                sent_login = True
            if sent_login and not shell_ready and ("#" in txt[-160:] or "$" in txt[-160:]):
                shell_ready = True
            if shell_ready and not sent_cmd:
                payload = ("cat << 'P0EOF' > /tmp/p0-net.sh\n" + guest_cmd + "\nP0EOF\nsh /tmp/p0-net.sh\n").encode("utf-8")
                # Pace serial writes in small chunks so the 16-byte PL011 UART RX FIFO never overflows
                for off in range(0, len(payload), 12):
                    p.stdin.write(payload[off:off + 12])
                    p.stdin.flush()
                    time.sleep(0.015)
                sent_cmd = True
            if "P0-LIVE-21-GUEST-OK" in txt or "P0-LIVE-21-GUEST-FAIL" in txt or "panic(" in txt:
                break
finally:
    try:
        os.killpg(os.getpgid(p.pid), signal.SIGTERM)
        p.wait(timeout=5)
    except Exception:
        try:
            os.killpg(os.getpgid(p.pid), signal.SIGKILL)
            p.wait(timeout=5)
        except Exception:
            pass
    ser.close()
    qlog.close()
PYEOF

    gate_info "[$_arch] Guest Gate Summary"
    grep -a -E "^CHECK |^P0-LIVE-21-GUEST|eden-ipconfigd:" "$_serial" || true

    gate_assert_serial_clean "$_serial"

    _boot_fb=$(grep -a -cE "QEMU_BOOTSTRAP|temporary 10\.0\.2\.15/24 bootstrap" "$_serial" 2>/dev/null || true)
    if [ "$_boot_fb" = "0" ]; then
        check_pass "guest.${_arch}.no_qemu_bootstrap_log" "0"
    else
        check_fail "guest.${_arch}.no_qemu_bootstrap_log" "found $_boot_fb bootstrap fallback log lines"
    fi

    _spam51=$(grep -a -cE "eden-ipconfigd:.*errno=51" "$_serial" 2>/dev/null || true)
    if [ "$_spam51" = "0" ]; then
        check_pass "guest.${_arch}.zero_errno51_spam" "0"
    else
        check_fail "guest.${_arch}.zero_errno51_spam" "found $_spam51 errno=51 lines"
    fi

    if ! grep -a -q "^P0-LIVE-21-GUEST-OK" "$_serial" 2>/dev/null; then
        tail -n 80 "$_serial" >&2 || true
        gate_die "[$_arch] Guest checks did not reach P0-LIVE-21-GUEST-OK (see $_serial)"
    fi

    if [ "$FAILS" -ne 0 ]; then
        gate_die "[$_arch] Post-boot checks failed (FAILS=$FAILS)"
    fi
    gate_info "[$_arch] COLD DESKTOP NETWORK BOOT PASS"
}

for _arch in $GATE_ARCHES; do
    run_cold_desktop_gate "$_arch"
done

echo "CHECK overall: PASS (FAILS=0)"
echo "GATE-OK"
exit 0
