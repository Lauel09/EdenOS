#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-NET-4-urlsession-gate.sh -- Host macOS + Dual-Arch (arm64 HVF + amd64 TCG)
# cold-boot verification gate for P8-NET-4:
#   - Host macOS baseline probe (FAILS=0)
#   - Binary hygiene (lipo -archs, otool -D, otool -L with 0 host path leaks) on
#     libcurl.4.dylib, CFNetwork.framework, Foundation.framework, and guest probe
#   - Exported CFNetwork & Foundation symbol verification
#   - Live arm64 HVF & amd64 TCG QEMU guests:
#       * libcurl 8.x feature flags (HTTP2, HTTP3, LIBZ, ZSTD, ASYNCHDNS)
#       * NSURLSessionDataTask custom headers (Authorization + X-Custom-Eden),
#         TLS 1.3 + HTTP/2 (h2) multiplexing, HTTP/3 (h3 QUIC)
#       * CFReadStreamCreateForHTTPRequest custom headers + auto-redirect
#       * NSHTTPCookieStorage SQLite persistence across child process restart
#       * NSURLCredentialStorage SecItem Keychain persistence across restart
#       * NSURLCache max-age=60, ETag/If-None-Match 304, removeAllCachedResponses
#       * NSURLSessionWebSocketTask custom headers + text/binary echo over wss://
#       * CFNetworkCopySystemProxySettings / CFNetworkCopyProxiesForURL / PAC
#         + NSURLSession HTTP proxy routing
#       * CFNetServices lifecycle smoke
#
# Usage:
#   sh tools/tests/HB-P8-NET-4-urlsession-gate.sh [--arch arm64|amd64|both]
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"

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
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$TC/usr/bin/clang" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
LOCK="$COORD/buildlock"
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-NET-4}"
CCACHE_BIN=$(command -v ccache 2>/dev/null || true)
mkdir -p "$OUT_BASE" "$COORD" "$BUILD/ccache"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-NET-4 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }

run_host_baseline() {
    echo "=== [host] Compiling & running macOS host baseline probe ==="
    /usr/bin/clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fblocks \
        -o "$OUT_BASE/HB-P8-NET-4-host-probe" \
        "$ROOT/tools/tests/HB-P8-NET-4-urlsession-probe.m" \
        -framework Foundation -framework CFNetwork -framework Security -framework SystemConfiguration
    "$OUT_BASE/HB-P8-NET-4-host-probe" | tee "$OUT_BASE/host-probe.log"
    if ! grep -q "HB-P8-NET-4-probe FAILS=0" "$OUT_BASE/host-probe.log"; then
        echo "FAIL [host] macOS baseline probe failed" >&2
        exit 1
    fi
    echo "PASS [host] macOS baseline probe FAILS=0"
}

check_hygiene() {
    _arch="$1"
    _sys="$2"
    _want="$3"
    echo "=== [$_arch] Binary hygiene & ABI symbol check ==="
    for rel in \
        usr/lib/libcurl.4.dylib \
        System/Library/Frameworks/CFNetwork.framework/Versions/A/CFNetwork \
        System/Library/Frameworks/Foundation.framework/Versions/C/Foundation \
        usr/local/bin/HB-P8-NET-4-urlsession-probe; do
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

    # Verify libcurl direct links to staged sysroot P8-NET-1 libs
    _curl_deps=$(otool -L "$_sys/usr/lib/libcurl.4.dylib")
    for req in libssl.3.dylib libcrypto.3.dylib libnghttp2.14.dylib libngtcp2.16.dylib libngtcp2_crypto_ossl.0.dylib libnghttp3.9.dylib libcares.2.dylib libzstd.1.dylib libz.1.dylib; do
        if ! echo "$_curl_deps" | grep -q "/usr/lib/$req"; then
            echo "FAIL [$_arch] libcurl.4.dylib missing link to /usr/lib/$req" >&2
            exit 1
        fi
    done

    # Verify Foundation direct links to Network, CFNetwork, Security, libcurl, libsqlite3
    _fnd_deps=$(otool -L "$_sys/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation")
    for req in \
        /System/Library/Frameworks/Network.framework/Versions/A/Network \
        /System/Library/Frameworks/CFNetwork.framework/Versions/A/CFNetwork \
        /System/Library/Frameworks/Security.framework/Versions/A/Security \
        /usr/lib/libcurl.4.dylib \
        /usr/lib/libsqlite3.dylib; do
        if ! echo "$_fnd_deps" | grep -q "$req"; then
            echo "FAIL [$_arch] Foundation missing link to $req" >&2
            exit 1
        fi
    done

    # Verify CFNetwork exported symbols
    _cfn_syms=$(nm -gU "$_sys/System/Library/Frameworks/CFNetwork.framework/Versions/A/CFNetwork")
    for sym in \
        _CFNetServiceCreate \
        _CFNetServiceBrowserCreate \
        _CFNetServiceMonitorCreate \
        _CFNetworkCopySystemProxySettings \
        _CFNetworkCopyProxiesForURL \
        _CFNetworkCopyProxiesForAutoConfigurationScript \
        _CFReadStreamCreateForHTTPRequest; do
        if ! echo "$_cfn_syms" | grep -q " $sym$"; then
            echo "FAIL [$_arch] CFNetwork missing exported symbol $sym" >&2
            exit 1
        fi
    done

    echo "PASS [$_arch] hygiene.all_binaries_clean_and_abi_verified (arch=$_want, 0 host leaks)"
}

build_probe() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _tr="aarch64-apple-darwin19"; _want="arm64"; _extra=""
        _sys="$BUILD/sysroot-arm64"; _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
    else
        _tr="x86_64-apple-darwin19"; _want="x86_64"; _extra="-mno-avx -mno-avx2"
        _sys="$BUILD/sysroot-amd64"; _sdk="$ROOT/out/amd64-sdk"
    fi
    mkdir -p "$_sys/usr/local/bin"
    echo "=== [$_arch] Compiling HB-P8-NET-4-urlsession-probe ==="
    unset MACOSX_DEPLOYMENT_TARGET
    export CCACHE_DIR="$BUILD/ccache"
    # shellcheck disable=SC2086
    ${CCACHE_BIN:+"$CCACHE_BIN"} "$TC/usr/bin/clang" --target="$_tr" $_extra -O2 \
        -Wall -Wextra -Wno-deprecated-declarations -Wno-nullability-completeness \
        -Wno-missing-method-return-type -Wno-ignored-pragmas \
        -fblocks --sysroot="$_sdk" -mmacos-version-min=10.15 \
        -D__EDENOS__ -D__RAVYNOS__ -include os/availability.h \
        -I"$_sys/usr/include" \
        -F"$_sys/System/Library/Frameworks" \
        --ld-path="$TC/usr/bin/ld64" \
        -L"$_sdk/usr/lib" -L"$_sys/usr/lib" \
        -o "$_sys/usr/local/bin/HB-P8-NET-4-urlsession-probe" \
        "$ROOT/tools/tests/HB-P8-NET-4-urlsession-probe.m" \
        -framework Foundation -framework CFNetwork -framework Security \
        -framework SystemConfiguration -framework Network \
        -lcurl -lssl -lcrypto -lnghttp2 -lngtcp2 -lngtcp2_crypto_ossl -lnghttp3 -lSystem
    chmod 755 "$_sys/usr/local/bin/HB-P8-NET-4-urlsession-probe"
    check_hygiene "$_arch" "$_sys" "$_want"
}

stage_guest_cmds() {
    _sys="$1"
    mkdir -p "$_sys/usr/local/share"
    cat > "$_sys/usr/local/share/p8-net-4-gate.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P8-NET-4-GUEST: Waiting for network, configd, securityd, mDNSResponder ==="
w=0
while [ "$w" -lt 30 ]; do
    has_ip=$(ifconfig -a 2>/dev/null | grep "inet " | grep -v "127.0.0.1" | wc -l | tr -d ' ')
    if [ "$has_ip" -gt 0 ] && [ -S /var/run/mDNSResponder ]; then
        break
    fi
    sleep 0.5
    w=$((w + 1))
done

# Run compiled Objective-C probe
/usr/local/bin/HB-P8-NET-4-urlsession-probe
PRC=$?
if [ "$PRC" -ne 0 ]; then
    echo "FAIL: probe.rc=$PRC"
    FAILS=$((FAILS + 1))
fi

# Check zero crash corpses
CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-NET-4-GUEST crash_corpses=$CORPSES"
if [ "$CORPSES" != "0" ]; then
    FAILS=$((FAILS + 1))
fi

echo "P8-NET-4-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-NET-4-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/p8-net-4-gate.sh"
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

    if [ "$_arch" = "arm64" ]; then
        _sys="$BUILD/sysroot-arm64"; _mka="arm64"
    else
        _sys="$BUILD/sysroot-amd64"; _mka="x86_64"
    fi

    acquire_lock
    stage_guest_cmds "$_sys"
    sh "$ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
        --root "$_sys" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
    release_lock

    echo "=== [$_arch] Cold-booting QEMU with virtio-net-pci (SLIRP) ==="
    eden_qemu_select "$_arch" --firmware
    python3 - "$_arch" "$_out" << 'PYEOF'
import os, select, subprocess, sys, time

arch, out = sys.argv[1], sys.argv[2]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")

if arch == "arm64":
    argv = [
        os.environ["EDEN_QEMU_BIN"], "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", os.environ["EDEN_QEMU_FW"],
        "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
        "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
    ]
else:
    argv = [
        os.environ["EDEN_QEMU_BIN"], "-M", "q35", "-cpu", "Penryn",
        "-m", "2G", "-accel", "tcg", "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", "if=pflash,format=raw,readonly=on,file=" + os.environ["EDEN_QEMU_FW"],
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
                p.stdin.write(b"sh /usr/local/share/p8-net-4-gate.sh\n"); p.stdin.flush(); sent_cmd = True
            if "GATE-OK" in txt or "FAIL: P8-NET-4-GUEST" in txt or "panic(" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF

    echo "=== [$_arch] Guest Gate Output ==="
    grep -E "PASS:|FAIL:|P8-NET-4-GUEST|HB-P8-NET-4-probe|GATE-OK|=== HB-P8-NET-4" "$_out/serial.log" || true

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
    echo "=== [$_arch] HB-P8-NET-4-URLSESSION-GATE PASS ==="
}

run_host_baseline

for a in $ARCHES; do
    build_probe "$a"
done

for a in $ARCHES; do
    run_gate "$a"
done

echo "HB-P8-NET-4-URLSESSION-GATE-ALL-PASS"
