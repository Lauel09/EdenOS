#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-L1-amd64-parity-gate.sh: Consolidated cold-boot x86_64 parity gate (<400 LoC).
# Verifies R1-R9, live daemons (logd, ReportCrash, cfprefsd, distnoted, lsd,
# notifyd, pboard, SkyLightServer, ifnamer, ipconfigd, mDNSResponder),
# networking (virtio-net-pci + DHCP + DNS + Network/CFNetwork/NSURLSession TLS 1.3
# + SecTrust), Denim xcrun/xcode-select, and core frameworks on qemu-system-x86_64.
set -euo pipefail

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
IMG_BASE=${1:-"$ROOT/out/amd64-bringup/eden-amd64"}
OUT_DIR=${2:-"$ROOT/out/amd64-bringup/parity-gate"}
TIMEOUT=${AMD64_GATE_TIMEOUT:-360}
WITH_HTTPS=${AMD64_GATE_HTTPS:-1}

QEMU=${QEMU:-/opt/homebrew/bin/qemu-system-x86_64}
FW=${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}
ESP="${IMG_BASE}.esp.img"
HFS="${IMG_BASE}.hfs.img"

[ -x "$QEMU" ] || { echo "FAIL: missing $QEMU" >&2; exit 2; }
[ -f "$FW" ]   || { echo "FAIL: missing $FW" >&2; exit 2; }
[ -f "$ESP" ]  || { echo "FAIL: missing $ESP" >&2; exit 2; }
[ -f "$HFS" ]  || { echo "FAIL: missing $HFS" >&2; exit 2; }

mkdir -p "$OUT_DIR"
SERIAL="$OUT_DIR/serial.log"
CLEAN="$OUT_DIR/serial.clean.log"
QERR="$OUT_DIR/qemu.stderr"
CMDS="$OUT_DIR/guest-cmds.txt"

PROBE_ARGS=""
[ "$WITH_HTTPS" = "1" ] && PROBE_ARGS="--https"

cat > "$CMDS" <<EOF
root
uname -a
id
launchctl list
ifconfig en0
cat /etc/resolv.conf
/usr/local/bin/HB-L1-amd64-probe $PROBE_ARGS
/usr/bin/log show --source kernel | head -n 5
/usr/bin/log show | grep AMD64_OSLOG_MARKER_7741 | head -n 3
/usr/bin/xcrun --version
/usr/bin/xcode-select --version
echo "HB_L1_AMD64_GATE_DONE"
EOF

python3 - "$QEMU" "$FW" "$ESP" "$HFS" "$SERIAL" "$QERR" "$CMDS" "$TIMEOUT" <<'PY'
import os, re, select, subprocess, sys, time

qemu, fw, esp, hfs, serial_path, qerr_path, cmd_path, timeout_s = sys.argv[1:9]
timeout = float(timeout_s)

argv = [
    qemu, "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg",
    "-device", "virtio-rng-pci",
    "-netdev", "user,id=net0",
    "-device", "virtio-net-pci,netdev=net0",
    "-drive", f"file={esp},format=raw,file.locking=off",
    "-drive", f"file={hfs},format=raw,file.locking=off",
    "-drive", f"if=pflash,format=raw,readonly=on,file={fw}",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

cmds = [ln.rstrip("\r\n") for ln in open(cmd_path, encoding="utf-8") if ln.strip()]
logf = open(serial_path, "wb", buffering=0)
errf = open(qerr_path, "wb", buffering=0)
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf, bufsize=0)

def clean(b):
    s = b.decode("utf-8", "replace").replace("\r", "")
    return re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)

buf = bytearray()
sent_login = False
cmd_idx = 0
last_send = 0.0
t0 = time.time()
rc = 1
reason = "timeout"

try:
    fd = proc.stdout.fileno()
    while time.time() - t0 < timeout:
        if proc.poll() is not None:
            reason = f"qemu exited ({proc.returncode})"
            break
        r, _, _ = select.select([fd], [], [], 0.5)
        if r:
            chunk = os.read(fd, 4096)
            if chunk:
                logf.write(chunk)
                buf.extend(chunk)
        txt = clean(buf)
        if "panic(" in txt or "Kernel panic" in txt or "Debugger called:" in txt:
            time.sleep(2.0)
            reason = "kernel panic detected"
            break
        if re.search(r"^HB_L1_AMD64_GATE_DONE$", txt, re.M):
            rc = 0
            reason = "gate commands completed"
            break
        if not sent_login and "login:" in txt:
            sent_login = True
            proc.stdin.write((cmds[0] + "\n").encode())
            proc.stdin.flush()
            cmd_idx = 1
            last_send = time.time()
        elif sent_login and cmd_idx < len(cmds):
            gap = 12.0 if "HB-L1-amd64-probe" in cmds[cmd_idx - 1] else 5.0
            if (time.time() - last_send) >= gap:
                proc.stdin.write((cmds[cmd_idx] + "\n").encode())
                proc.stdin.flush()
                cmd_idx += 1
                last_send = time.time()
finally:
    try:
        proc.terminate()
        proc.wait(timeout=3)
    except Exception:
        try:
            proc.kill()
            proc.wait(timeout=2)
        except Exception:
            pass
    logf.close()
    errf.close()

print(f"QEMU_RUN rc={rc} elapsed={time.time()-t0:.1f}s reason={reason}")
sys.exit(rc)
PY

python3 - "$SERIAL" "$CLEAN" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "")
raw = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw)
open(sys.argv[2], "w", encoding="utf-8").write(raw)
PY

FAILS=0
check_re() {
    local label="$1" pattern="$2"
    if grep -Eq -- "$pattern" "$CLEAN"; then
        printf "  PASS  %s\n" "$label"
    else
        printf "  FAIL  %s (missing /%s/)\n" "$label" "$pattern"
        FAILS=$((FAILS + 1))
    fi
}
forbid_re() {
    local label="$1" pattern="$2"
    if grep -Eq -- "$pattern" "$CLEAN"; then
        printf "  FAIL  %s (forbidden /%s/ found)\n" "$label" "$pattern"
        FAILS=$((FAILS + 1))
    else
        printf "  PASS  %s\n" "$label"
    fi
}

echo "=== HB-L1-amd64-parity-gate assertions ==="
forbid_re "Zero kernel panics" "panic\(|Kernel panic|Debugger called:"
forbid_re "Zero EXC_CORPSE_NOTIFY error code: 5" "EXC_CORPSE_NOTIFY error code: 5"
check_re "R1-R8 XNU x86_64 kernel" "RELEASE_X86_64"
check_re "R9 root shell uid=0" "uid=0\(root\)"
check_re "Daemon: ReportCrash registered" "ReportCrash: registered host EXC_MASK_CORPSE_NOTIFY handler"
check_re "Daemon: logd live" "com\.apple\.logd"
check_re "Daemon: cfprefsd live" "cfprefsd: listening on com\.apple\.cfprefsd\.daemon"
check_re "Daemon: distnoted live" "distnoted: listening on com\.apple\.distributed_notifications@1v3"
check_re "Daemon: lsd live" "lsd: listening on /tmp/eden-lsd-root-0\.sock"
check_re "Daemon: notifyd live" "com\.apple\.notifyd"
check_re "Daemon: pboard live" "pboard: checked in com\.apple\.pasteboard\.1"
check_re "Daemon: SkyLightServer live" "W4SKY ready ports=9"
check_re "Probe: os_log emitted" "^PROBE_OSLOG=OK$"
check_re "Probe: logd captured os_log" "AMD64_OSLOG_MARKER_7741"
check_re "Probe: CoreFoundation + cfprefsd" "^PROBE_CFPREFS=OK"
check_re "Probe: Foundation" "^PROBE_FOUNDATION=OK$"
check_re "Probe: IOSurface" "^PROBE_IOSURFACE=OK$"
check_re "Probe: CoreGraphics + ImageIO" "^PROBE_CG_IMAGEIO=OK$"
check_re "Probe: CoreText" "^PROBE_CORETEXT=OK$"
check_re "Probe: LaunchServices" "^PROBE_LAUNCHSERVICES=OK"
check_re "Probe: Daemon bootstrap ports" "^PROBE_DAEMONS=OK"
check_re "Probe: Network/CFNetwork/SecTrust" "^PROBE_NETFW_SECTRU=OK"
check_re "Network: virtio-net en0 DHCP IP" "inet 10\.0\.2\.15"
check_re "Network: DNS resolv.conf" "nameserver 10\.0\.2\.3"
if [ "$WITH_HTTPS" = "1" ]; then
    check_re "Network: NSURLSession HTTPS TLS 1.3" "^PROBE_HTTPS_TLS=OK"
fi
check_re "Probe: overall 0 fails" "^AMD64_PARITY_PROBE_DONE fails=0$"
check_re "Denim: xcrun/xcode-select" "xcrun version|xcode-select version"

echo "=== SUMMARY: FAILS=$FAILS (log: $CLEAN) ==="
[ "$FAILS" -eq 0 ]
