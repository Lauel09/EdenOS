#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-NET-2-configd-bonjour-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG)
# cold-boot verification gate for P8-NET-2:
#   - Event-driven PF_ROUTE configd + Mach notifications
#   - SystemConfiguration.framework Mach MIG (no plist polling) + live SCNetworkReachability + SCPreferences
#   - Multi-NIC PF_ROUTE eden-ipconfigd publishing into configd
#   - Non-root mDNSResponder (no -debug) + .local direct mdns routing in libsystem_info
#   - Foundation NSNetService / NSNetServiceBrowser via libdns_sd
#   - Binary hygiene (lipo -archs, otool -D, otool -L -- 0 host leaks)
#
# Usage:
#   sh tools/tests/HB-P8-NET-2-configd-bonjour-gate.sh [--arch arm64|amd64|both]
set -eu
for _p in /usr/local/bin /opt/homebrew/bin; do [ -d "$_p" ] && case ":$PATH:" in *":$_p:"*) ;; *) PATH="$_p:$PATH" ;; esac; done
export PATH

ARCH_MODE="both"
while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "Unknown --arch: $ARCH_MODE" >&2; exit 2 ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$TC/usr/bin/clang" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
LOCK="$COORD/buildlock"
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-NET-2}"
CCACHE_BIN=$(command -v ccache 2>/dev/null || true)
mkdir -p "$OUT_BASE" "$COORD" "$BUILD/ccache"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-NET-2 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }

check_hygiene() {
    _arch="$1"
    _sys="$2"
    _want="$3"
    echo "=== [$_arch] Binary hygiene check ==="
    for rel in \
        usr/libexec/configd \
        usr/libexec/eden-ipconfigd \
        usr/sbin/mDNSResponder \
        usr/lib/system/libsystem_info.dylib \
        System/Library/Frameworks/SystemConfiguration.framework/Versions/A/SystemConfiguration \
        System/Library/Frameworks/Foundation.framework/Versions/C/Foundation \
        usr/local/bin/HB-P8-NET-2-probe; do
        f="$_sys/$rel"
        if [ ! -f "$f" ]; then
            echo "FAIL [$_arch] missing $f" >&2
            exit 1
        fi
        _la=$(lipo -archs "$f")
        if [ "$_la" != "$_want" ]; then
            echo "FAIL [$_arch] lipo -archs $f = $_la (want $_want)" >&2
            exit 1
        fi
        _leaks=$( { otool -D "$f" | tail -n +2; otool -L "$f" | tail -n +2; } | grep -E "/opt/homebrew|/usr/local|/Users/" || true )
        if [ -n "$_leaks" ]; then
            echo "FAIL [$_arch] host path leak in $f: $_leaks" >&2
            exit 1
        fi
    done
    echo "PASS [$_arch] hygiene.all_7_binaries_clean (arch=$_want, 0 host leaks)"
}

build_probe() {
    _arch="$1"
    _sys="$BUILD/sysroot-$_arch"
    if [ "$ARCH_MODE" != "both" ] && [ -n "${EDEN_SYSROOT:-}" ]; then
        _sys="$EDEN_SYSROOT"
    fi
    if [ "$_arch" = "arm64" ]; then
        _tr="aarch64-apple-darwin19"; _want="arm64"
        _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
    else
        _tr="x86_64-apple-darwin19"; _want="x86_64"
        _sdk="$ROOT/out/amd64-sdk"
    fi
    mkdir -p "$_sys/usr/local/bin"
    echo "=== [$_arch] Compiling HB-P8-NET-2-probe ==="
    unset MACOSX_DEPLOYMENT_TARGET
    export CCACHE_DIR="$BUILD/ccache"
    ${CCACHE_BIN:+"$CCACHE_BIN"} "$TC/usr/bin/clang" --target="$_tr" -x objective-c -O2 \
        -Wall -Wextra -Wno-deprecated-declarations -Wno-nullability-completeness \
        -Wno-missing-method-return-type -Wno-ignored-pragmas \
        -fblocks --sysroot="$_sdk" -mmacos-version-min=10.15 \
        -I"$ROOT/Frameworks" -I"$ROOT/Frameworks/SystemConfiguration" \
        --ld-path="$TC/usr/bin/ld64" \
        -F"$_sys/System/Library/Frameworks" \
        -L"$_sdk/usr/lib" -L"$_sys/usr/lib" \
        -o "$_sys/usr/local/bin/HB-P8-NET-2-probe" \
        "$ROOT/tools/tests/HB-P8-NET-2-probe.m" \
        -framework Foundation -framework CoreFoundation -framework SystemConfiguration \
        -lobjc -lSystem
    chmod 755 "$_sys/usr/local/bin/HB-P8-NET-2-probe"
    check_hygiene "$_arch" "$_sys" "$_want"
}

stage_guest_cmds() {
    _sys="$1"
    mkdir -p "$_sys/usr/local/share"
    cat > "$_sys/usr/local/share/p8-net-2-gate.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P8-NET-2-GUEST: Waiting for network & daemons ==="
# Wait up to 15s for en0 IPv4 + configd + mDNSResponder socket
w=0
while [ "$w" -lt 30 ]; do
    has_ip=$(ifconfig en0 2>/dev/null | grep -c "inet " || true)
    if [ "$has_ip" -gt 0 ] && [ -S /var/run/mDNSResponder ]; then
        break
    fi
    sleep 0.5
    w=$((w + 1))
done

echo "--- ifconfig en0 ---"
ifconfig en0 2>/dev/null || true
echo "--- ps daemons ---"
ps -axo pid,uid,gid,args | grep -E "configd|ipconfigd|mDNSResponder" | grep -v grep || true

# 1. Verify configd running
if ps -axo args | grep -v grep | grep -q "/usr/libexec/configd"; then
    echo "PASS: daemon.configd_running"
else
    echo "FAIL: daemon.configd_running"
    FAILS=$((FAILS + 1))
fi

# 2. Verify eden-ipconfigd running
if ps -axo args | grep -v grep | grep -q "/usr/libexec/eden-ipconfigd"; then
    echo "PASS: daemon.eden_ipconfigd_running"
else
    echo "FAIL: daemon.eden_ipconfigd_running"
    FAILS=$((FAILS + 1))
fi

# 3. Verify mDNSResponder running as non-root UID and without -debug
MDNS_LINE=$(ps -axo uid,args | grep "/usr/sbin/mDNSResponder" | grep -v grep | head -n 1 || true)
MDNS_UID=$(echo "$MDNS_LINE" | awk '{print $1}')
if [ -n "$MDNS_UID" ] && [ "$MDNS_UID" != "0" ]; then
    echo "PASS: daemon.mdns_nonroot (uid=$MDNS_UID)"
else
    echo "FAIL: daemon.mdns_nonroot (line=$MDNS_LINE)"
    FAILS=$((FAILS + 1))
fi

if echo "$MDNS_LINE" | grep -q -- "-debug"; then
    echo "FAIL: daemon.mdns_no_debug_flag ($MDNS_LINE)"
    FAILS=$((FAILS + 1))
else
    echo "PASS: daemon.mdns_no_debug_flag"
fi

if [ -S /var/run/mDNSResponder ]; then
    echo "PASS: daemon.mdns_socket_active"
else
    echo "FAIL: daemon.mdns_socket_active"
    FAILS=$((FAILS + 1))
fi

# 4. Run compiled Objective-C/C probe
/usr/local/bin/HB-P8-NET-2-probe
PRC=$?
if [ "$PRC" -ne 0 ]; then
    echo "FAIL: probe.rc=$PRC"
    FAILS=$((FAILS + 1))
fi

# 5. Check zero crash corpses
CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-NET-2-GUEST crash_corpses=$CORPSES"
if [ "$CORPSES" != "0" ]; then
    FAILS=$((FAILS + 1))
fi

echo "P8-NET-2-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-NET-2-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/p8-net-2-gate.sh"
}

run_gate() {
    _arch="$1"
    _out="$OUT_BASE/$_arch"
    mkdir -p "$_out"
    cleanup_gate() {
        [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
        rm -f "$_out/qemu.pid"
    }
    trap cleanup_gate INT TERM EXIT
    cleanup_gate
    rm -f "$_out/serial.log" "$_out/qemu.log"

    _sys="$BUILD/sysroot-$_arch"
    if [ "$ARCH_MODE" != "both" ] && [ -n "${EDEN_SYSROOT:-}" ]; then
        _sys="$EDEN_SYSROOT"
    fi
    if [ "$_arch" = "arm64" ]; then
        _mka="arm64"
    else
        _mka="x86_64"
    fi

    acquire_lock
    stage_guest_cmds "$_sys"
    sh "$ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
        --root "$_sys" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
    release_lock

    echo "=== [$_arch] Cold-booting QEMU with virtio-net-pci (SLIRP) ==="
    python3 - "$_arch" "$_out" << 'PYEOF'
import os, select, shutil, subprocess, sys, time

arch, out = sys.argv[1], sys.argv[2]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")

def resolve_qemu_and_edk2(arch):
    qname = "qemu-system-aarch64" if arch == "arm64" else "qemu-system-x86_64"
    fname = "edk2-aarch64-code.fd" if arch == "arm64" else "edk2-x86_64-code.fd"
    qbin = os.environ.get("EDEN_QEMU_BIN") or shutil.which(qname)
    if not qbin or not os.access(qbin, os.X_OK):
        raise SystemExit(f"FAIL [{arch}]: {qname} not found (set EDEN_QEMU_BIN or add to PATH)")
    fw_env = os.environ.get("EDEN_EDK2_FD") or (
        os.environ.get("LADDER_FW") if arch == "arm64" else os.environ.get("OVMF_CODE")
    )
    candidates = [fw_env] if fw_env else []
    qprefix = os.path.dirname(os.path.dirname(os.path.realpath(qbin)))
    candidates.extend([
        os.path.join(qprefix, "share", "qemu", fname),
        f"/usr/local/share/qemu/{fname}",
        f"/usr/share/qemu/{fname}",
        f"/usr/share/edk2/aarch64/{fname}" if arch == "arm64" else f"/usr/share/edk2/ovmf/{fname}",
    ])
    fw = next((c for c in candidates if c and os.path.isfile(c)), None)
    if not fw:
        raise SystemExit(f"FAIL [{arch}]: {fname} not found (set EDEN_EDK2_FD)")
    return qbin, fw

qbin, edk2_fd = resolve_qemu_and_edk2(arch)

if arch == "arm64":
    argv = [
        qbin, "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", edk2_fd,
        "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
        "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
    ]
else:
    argv = [
        qbin, "-M", "q35", "-cpu", "Penryn",
        "-m", "2G", "-accel", "tcg", "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={edk2_fd}",
    ]

argv += [
    "-netdev", "user,id=net0",
    "-device", "virtio-net-pci,netdev=net0",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

ser = open(os.path.join(out, "serial.log"), "wb", buffering=0)
p = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                     stderr=open(os.path.join(out, "qemu.log"), "wb"), bufsize=0)
open(os.path.join(out, "qemu.pid"), "w").write(str(p.pid))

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
                p.stdin.write(b"root\n"); p.stdin.flush(); sent_login = True
            if sent_login and not shell_ready and ("#" in txt[-120:] or "$" in txt[-120:]):
                shell_ready = True
            if shell_ready and not sent_cmd:
                p.stdin.write(b"sh /usr/local/share/p8-net-2-gate.sh\n"); p.stdin.flush(); sent_cmd = True
            if "GATE-OK" in txt or "FAIL: P8-NET-2-GUEST" in txt or "panic(" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF

    echo "=== [$_arch] Guest Gate Output ==="
    grep -E "PASS:|FAIL:|P8-NET-2-GUEST|GATE-OK|=== HB-P8-NET-2-probe" "$_out/serial.log" || true

    if grep -q "panic(" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] kernel panic detected in $_out/serial.log" >&2
        tail -n 40 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] missing GATE-OK in $_out/serial.log" >&2
        tail -n 80 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P8-NET-2-CONFIGD-BONJOUR-GATE PASS ==="
}

for a in $ARCHES; do
    build_probe "$a"
done

for a in $ARCHES; do
    run_gate "$a"
done

echo "HB-P8-NET-2-CONFIGD-BONJOUR-GATE-ALL-PASS"
