#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-L3-tls-gate.sh: Cold-boot QEMU gate for NSURLSessionDataTask TLS 1.3 +
# SecTrustEvaluateWithError on arm64 and amd64 (<300 LoC).
set -euo pipefail

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BASE=$(CDPATH= cd -- "$ROOT/.." && pwd -P)
BUILD="$BASE/build"
OUT="$ROOT/out/HB-L3-tls"
CERTS="$OUT/certs"
LOCK="$BASE/coord/buildlock"
ARCH_MODE="both"

while [ $# -gt 0 ]; do
    case "$1" in
        --arch) shift; ARCH_MODE="${1:-both}" ;;
        --arch=*) ARCH_MODE="${1#--arch=}" ;;
        *) echo "usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
    shift
done

mkdir -p "$CERTS" "$OUT/arm64" "$OUT/amd64"

if [ ! -s "$CERTS/selfsigned.der" ]; then
    rm -rf "$CERTS"/*
    mkdir -p "$CERTS/newcerts"
    : > "$CERTS/index.txt"
    echo "1000" > "$CERTS/serial"
    openssl req -x509 -newkey rsa:2048 -sha256 -nodes -keyout "$CERTS/ca.key" -out "$CERTS/ca.pem" \
        -days 3650 -subj "/CN=Eden HB-L3 TLS Test CA" \
        -addext "basicConstraints=critical,CA:TRUE" -addext "keyUsage=critical,keyCertSign,cRLSign" 2>/dev/null
    cat > "$CERTS/ca.cnf" <<EOF
[ca]
default_ca = CA_default
[CA_default]
dir = $CERTS
database = \$dir/index.txt
new_certs_dir = \$dir/newcerts
certificate = \$dir/ca.pem
serial = \$dir/serial
private_key = \$dir/ca.key
default_md = sha256
policy = policy_any
unique_subject = no
[policy_any]
commonName = supplied
[ext_valid]
basicConstraints = critical,CA:FALSE
keyUsage = critical,digitalSignature,keyEncipherment
extendedKeyUsage = serverAuth
subjectAltName = DNS:localhost
[ext_wrong]
basicConstraints = critical,CA:FALSE
keyUsage = critical,digitalSignature,keyEncipherment
extendedKeyUsage = serverAuth
subjectAltName = DNS:wrong.eden.test
EOF
    openssl req -newkey rsa:2048 -sha256 -nodes -keyout "$CERTS/valid.key" -out "$CERTS/valid.csr" -subj "/CN=localhost" 2>/dev/null
    openssl ca -batch -config "$CERTS/ca.cnf" -extensions ext_valid -days 365 -in "$CERTS/valid.csr" -out "$CERTS/valid.pem" 2>/dev/null
    openssl req -newkey rsa:2048 -sha256 -nodes -keyout "$CERTS/wrong.key" -out "$CERTS/wrong.csr" -subj "/CN=wrong.eden.test" 2>/dev/null
    openssl ca -batch -config "$CERTS/ca.cnf" -extensions ext_wrong -days 365 -in "$CERTS/wrong.csr" -out "$CERTS/wronghost.pem" 2>/dev/null
    openssl req -x509 -newkey rsa:2048 -sha256 -nodes -keyout "$CERTS/self.key" -out "$CERTS/selfsigned.pem" \
        -days 365 -subj "/CN=localhost" \
        -addext "basicConstraints=critical,CA:FALSE" -addext "subjectAltName=DNS:localhost" 2>/dev/null
    for name in ca valid wronghost selfsigned; do
        openssl x509 -in "$CERTS/$name.pem" -outform DER -out "$CERTS/$name.der"
    done
fi

acquire_lock() {
    local i=0
    while ! mkdir "$LOCK" 2>/dev/null; do
        i=$((i + 1)); [ $i -le 120 ] || { echo "FAIL: buildlock busy" >&2; exit 1; }
        sleep 5
    done
    printf 'HB-L3-tls-gate %s %s\n' "$$" "$1" > "$LOCK/owner"
}

release_lock() { rm -rf "$LOCK" 2>/dev/null || true; }

run_qemu_check() {
    local arch="$1" esp="$2" hfs="$3" outdir="$4" timeout="$5"
    local serial="$outdir/serial.log" clean="$outdir/serial.clean.log" qerr="$outdir/qemu.stderr"
    eden_qemu_select "$arch" --firmware
    python3 - "$arch" "$esp" "$hfs" "$serial" "$qerr" "$timeout" <<'PY'
import os, re, select, subprocess, sys, time
arch, esp, hfs, serial_p, qerr_p, tout = sys.argv[1:7]
timeout = float(tout)
if arch == "arm64":
    argv = [
        os.environ["EDEN_QEMU_BIN"],
        "-M", "virt,gic-version=3,highmem=on", "-accel", "hvf", "-cpu", "host", "-m", "2G",
        "-bios", os.environ["EDEN_QEMU_FW"],
        "-drive", f"if=none,id=esp,format=raw,file={esp}",
        "-device", "virtio-blk-device,drive=esp",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs}",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-rng-device",
        "-netdev", "user,id=net0", "-device", "virtio-net-pci,netdev=net0",
        "-snapshot", "-display", "none", "-monitor", "none",
        "-no-reboot", "-no-shutdown", "-serial", "stdio",
    ]
else:
    argv = [
        os.environ["EDEN_QEMU_BIN"],
        "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg",
        "-device", "virtio-rng-pci",
        "-netdev", "user,id=net0", "-device", "virtio-net-pci,netdev=net0",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file=" + os.environ["EDEN_QEMU_FW"],
        "-snapshot", "-display", "none", "-monitor", "none",
        "-no-reboot", "-no-shutdown", "-serial", "stdio",
    ]
cmds = ["root", "uname -a", "id", "/usr/local/bin/HB-L3-tls-probe /usr/local/share/HB-L3-tls", "echo HB_L3_TLS_GATE_DONE"]
logf = open(serial_p, "wb", buffering=0)
errf = open(qerr_p, "wb", buffering=0)
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf, bufsize=0)
def strip_ansi(b):
    return re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", b.decode("utf-8", "replace").replace("\r", ""))
buf = bytearray(); idx = 0; last = 0.0; t0 = time.time(); rc = 1
try:
    fd = proc.stdout.fileno()
    while time.time() - t0 < timeout:
        if proc.poll() is not None: break
        r, _, _ = select.select([fd], [], [], 0.5)
        if r:
            chunk = os.read(fd, 4096)
            if not chunk: break
            logf.write(chunk); buf.extend(chunk)
        txt = strip_ansi(buf)
        if "panic(" in txt or "Kernel panic" in txt or "Debugger called:" in txt:
            break
        if re.search(r"HB_L3_TLS_PROBE_(?:PASS|FAIL)\s+checks=\d+/\d+", txt) and re.search(r"(?<!echo )HB_L3_TLS_GATE_DONE", txt):
            rc = 0; break
        now = time.time()
        if idx == 0 and re.search(r"(?:^|\n)login:\s", txt):
            proc.stdin.write(b"root\n"); proc.stdin.flush(); idx = 1; last = now
        elif idx >= 1 and idx < len(cmds) and (now - last) >= 2.0:
            if idx == len(cmds) - 1 and "HB_L3_TLS_PROBE_" not in txt:
                continue
            tail = txt[-120:]
            if re.search(r"[#$]\s*$", tail) or (now - last) >= 12.0:
                proc.stdin.write((cmds[idx] + "\n").encode()); proc.stdin.flush(); idx += 1; last = now
finally:
    try: proc.terminate(); proc.wait(timeout=3)
    except Exception: proc.kill()
    logf.close(); errf.close()
sys.exit(rc)
PY
    python3 -c 'import re,sys; s=open(sys.argv[1],"rb").read().decode("utf-8","replace").replace("\r",""); open(sys.argv[2],"w").write(re.sub(r"\x1b\[[0-9;?]*[A-Za-z]","",s))' "$serial" "$clean"
    local fails=0
    check() {
        if grep -Eq "$2" "$clean"; then echo "  PASS [$arch]: $1"; else echo "  FAIL [$arch]: $1"; fails=$((fails + 1)); fi
    }
    if grep -Eq "panic\(|Kernel panic|Debugger called:" "$clean"; then
        echo "  FAIL [$arch]: Kernel panic detected"; fails=$((fails + 1))
    else
        echo "  PASS [$arch]: Zero kernel panics"
    fi
    if [ "$arch" = "arm64" ]; then
        check "R1-R8 XNU arm64 kernel" "RELEASE_ARM64|Darwin Kernel Version"
    else
        check "R1-R8 XNU x86_64 kernel" "RELEASE_X86_64"
    fi
    check "R9 root shell uid=0" "uid=0\(root\)"
    check "TLS13-DIRECT" "HB_L3_TLS_PASS TLS13-DIRECT"
    check "LIVE-EXAMPLE" "HB_L3_TLS_PASS LIVE-EXAMPLE"
    check "LIVE-GITHUB" "HB_L3_TLS_PASS LIVE-GITHUB"
    check "SECTRUST-VALID" "HB_L3_TLS_PASS SECTRUST-VALID"
    check "SECTRUST-REJECT-SELFSIGNED" "HB_L3_TLS_PASS SECTRUST-REJECT-SELFSIGNED"
    check "SECTRUST-REJECT-HOSTMISMATCH" "HB_L3_TLS_PASS SECTRUST-REJECT-HOSTMISMATCH"
    check "REDIRECT-HEADERS" "HB_L3_TLS_PASS REDIRECT-HEADERS"
    check "CONCURRENT-BATCH-4" "HB_L3_TLS_PASS CONCURRENT-BATCH-4"
    check "Probe 8/8 PASS" "^HB_L3_TLS_PROBE_PASS checks=8/8$"
    echo "=== [$arch] SUMMARY: FAILS=$fails (log: $clean) ==="
    [ "$fails" -eq 0 ]
}

run_arm64() {
    local sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
    local sys="$BUILD/sysroot-arm64"
    local bin="$OUT/arm64/HB-L3-tls-probe"
    xcrun clang -arch arm64 -O2 -Wno-deprecated-declarations --sysroot="$sdk" -mmacosx-version-min=11.0 \
        "$ROOT/tools/tests/HB-L3-tls-probe.m" -o "$bin" -framework Foundation -framework Security
    file "$bin" | grep -q "arm64" || { echo "FAIL: arm64 probe wrong arch"; exit 1; }
    acquire_lock "arm64-stage"
    trap release_lock EXIT
    mkdir -p "$sys/usr/local/bin" "$sys/usr/local/share/HB-L3-tls"
    cp -f "$bin" "$sys/usr/local/bin/HB-L3-tls-probe"
    cp -f "$CERTS"/*.der "$sys/usr/local/share/HB-L3-tls/"
    sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --root "$sys" \
        --boot-args "-v debug=0x8 serial=3" -o "$OUT/arm64/eden-arm64.img" >"$OUT/arm64/mkimage.log" 2>&1
    release_lock
    trap - EXIT
    run_qemu_check arm64 "$OUT/arm64/eden-arm64.esp.img" "$OUT/arm64/eden-arm64.hfs.img" "$OUT/arm64" "${ARM64_GATE_TIMEOUT:-240}"
}

run_amd64() {
    local sdk="$ROOT/out/amd64-sdk"
    local sys="$BUILD/sysroot-amd64"
    local bin="$OUT/amd64/HB-L3-tls-probe"
    xcrun clang -arch x86_64 -O2 -Wno-deprecated-declarations --sysroot="$sdk" -mmacosx-version-min=10.15 \
        "$ROOT/tools/tests/HB-L3-tls-probe.m" -o "$bin" -framework Foundation -framework Security
    file "$bin" | grep -q "x86_64" || { echo "FAIL: amd64 probe wrong arch"; exit 1; }
    mkdir -p "$sys/usr/local/bin" "$sys/usr/local/share/HB-L3-tls"
    cp -f "$bin" "$sys/usr/local/bin/HB-L3-tls-probe"
    cp -f "$CERTS"/*.der "$sys/usr/local/share/HB-L3-tls/"
    sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --root "$sys" \
        -o "$ROOT/out/amd64-bringup/eden-amd64.img" >"$OUT/amd64/mkimage.log" 2>&1
    run_qemu_check amd64 "$ROOT/out/amd64-bringup/eden-amd64.esp.img" "$ROOT/out/amd64-bringup/eden-amd64.hfs.img" "$OUT/amd64" "${AMD64_GATE_TIMEOUT:-360}"
}

case "$ARCH_MODE" in
    arm64) run_arm64 ;;
    amd64) run_amd64 ;;
    both)
        run_arm64
        run_amd64
        ;;
    *) echo "FAIL: unknown --arch $ARCH_MODE" >&2; exit 2 ;;
esac
echo "HB-L3-TLS-GATE ALL-PASS (arch=$ARCH_MODE)"
