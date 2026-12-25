#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-RT-2-objc-swift6-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG)
# verification gate for P8-RT-2 (objc4 macOS 12-15 ABI & Swift 6 Runtime Interop).
#
# Usage:
#   sh tools/tests/HB-P8-RT-2-objc-swift6-gate.sh [--arch arm64|amd64|both]
set -eu
for _p in /opt/homebrew/bin /usr/local/bin; do [ -d "$_p" ] && case ":$PATH:" in *":$_p:"*) ;; *) PATH="$PATH:$_p" ;; esac; done
export PATH

ARCH_MODE="both"
while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$TC/usr/bin/clang" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
LOCK="$COORD/buildlock"
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-rt2}"
OBJC_SRC="$ROOT/tools/tests/HB-P8-RT-2-objc-swift6-gate.m"
SWIFT_SRC="$ROOT/tools/tests/HB-P8-RT-2-objc-swift6-gate.swift"
HOST_REF="$ROOT/tools/tests/HB-P8-RT-2-host-ref.txt"
mkdir -p "$OUT_BASE" "$COORD"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-rt2 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }

# Tiny companion dylib source for objc_addLoadImageFunc2 dlopen check
DLOPEN_SRC="$OUT_BASE/dlopen_dummy.m"
cat > "$DLOPEN_SRC" << 'EOF'
#import <Foundation/Foundation.h>
@interface RT2DlopenDummy : NSObject
+ (int)ping;
@end
@implementation RT2DlopenDummy
+ (int)ping { return 777; }
@end
EOF

echo "=== [host] Compiling & running macOS reference probes (ObjC + Swift 6) ==="
/usr/bin/clang -O2 -fobjc-arc -shared -framework Foundation \
    -install_name "$OUT_BASE/libHB-P8-RT-2-dlopen.dylib" \
    "$DLOPEN_SRC" -o "$OUT_BASE/libHB-P8-RT-2-dlopen.dylib"
/usr/bin/clang -O2 -fobjc-arc -Wall -Wextra -Wno-deprecated-declarations \
    -framework Foundation "$OBJC_SRC" -o "$OUT_BASE/host-objc-probe"
/usr/bin/swiftc -O "$SWIFT_SRC" -o "$OUT_BASE/host-swift-probe"

{
    echo "# Host macOS objc4 + Swift 6 P8-RT-2 reference output"
    echo "# Host: $(uname -srm) / $(sw_vers -productName) $(sw_vers -productVersion)"
    echo ""
    echo "=== HOST-OBJC ==="
    RT2_HOST_MODE=1 "$OUT_BASE/host-objc-probe" "$OUT_BASE/libHB-P8-RT-2-dlopen.dylib"
    echo "=== HOST-SWIFT6 ==="
    RT2_HOST_MODE=1 "$OUT_BASE/host-swift-probe"
} > "$HOST_REF"

grep -E "^(PASS |FAIL |SUMMARY )" "$HOST_REF"

audit_and_compile_arch() {
    _arch="$1"
    _sys="$BUILD/sysroot-$_arch"
    if [ "$ARCH_MODE" != "both" ] && [ -n "${EDEN_SYSROOT:-}" ]; then
        _sys="$EDEN_SYSROOT"
    fi
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"; _tr="aarch64-apple-darwin"; _lipo_want="arm64"
        _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        _swift_target="arm64-apple-macosx11.0"
        _extra_cflags="-Wno-incompatible-sysroot"
        _host_isa_flags=""
    else
        _ta="x86_64"; _tr="x86_64-apple-darwin"; _lipo_want="x86_64"
        _sdk="$ROOT/out/amd64-sdk"
        _swift_target="x86_64-apple-macosx11.0"
        _extra_cflags="-mno-avx -mno-avx2 -mno-fma -Wno-incompatible-sysroot"
        _host_isa_flags="-mno-avx -mno-avx2 -mno-fma"
    fi

    echo "=== [$_arch] Hygiene audit of staged libobjc.A.dylib ==="
    _libobjc="$_sys/usr/lib/libobjc.A.dylib"
    [ -f "$_libobjc" ] || { echo "FAIL [$_arch] missing $_libobjc" >&2; exit 1; }

    _la=$(lipo -archs "$_libobjc")
    [ "$_la" = "$_lipo_want" ] || { echo "FAIL [$_arch] lipo -archs $_libobjc = $_la (want $_lipo_want)" >&2; exit 1; }

    _got_id=$(otool -D "$_libobjc" | tail -n 1 | tr -d ' \r')
    [ "$_got_id" = "/usr/lib/libobjc.A.dylib" ] || { echo "FAIL [$_arch] otool -D = $_got_id" >&2; exit 1; }

    if otool -L "$_libobjc" | tail -n +2 | grep -qE "/usr/local|/opt/homebrew|/Users/|@rpath"; then
        echo "FAIL [$_arch] host/@rpath leak in $_libobjc:" >&2
        otool -L "$_libobjc" >&2
        exit 1
    fi

    for _sym in _objc_setHook_lazyClassNamer _objc_addLoadImageFunc2 _objc_setHook_setAssociatedObject __objc_realizeClassFromSwift; do
        if ! nm -gU "$_libobjc" | grep -q " $_sym\$"; then
            echo "FAIL [$_arch] missing exported symbol $_sym in $_libobjc" >&2
            exit 1
        fi
    done

    if [ "$_arch" = "amd64" ]; then
        if objdump -d "$_libobjc" 2>/dev/null | grep -qE '%ymm|%zmm|\bv(add|sub|mul|div|fmadd|fmsub|mov|xor|and|or|broadcast|perm|pshuf|cvtph2ps|cvtps2ph)'; then
            echo "FAIL [$_arch] AVX/AVX2/FMA instruction detected in $_libobjc!" >&2
            exit 1
        fi
    fi
    echo "OK [$_arch] libobjc.A.dylib hygiene PASS (arch=$_la, 0 leaks, 4/4 symbols, 0 AVX)"

    echo "=== [$_arch] Compiling Mode 1 (native) + Mode 2 (stock MacOSX.sdk ObjC + Swift 6) probes ==="
    mkdir -p "$_sys/usr/local/bin" "$_sys/usr/local/lib"

    # Companion dlopen dylib (stock MacOSX.sdk)
    /usr/bin/clang -arch "$_ta" -O2 -fobjc-arc $_host_isa_flags \
        -mmacosx-version-min=11.0 -shared -framework Foundation \
        -install_name /usr/local/lib/libHB-P8-RT-2-dlopen.dylib \
        "$DLOPEN_SRC" -o "$_sys/usr/local/lib/libHB-P8-RT-2-dlopen.dylib"

    # Mode 1: EdenOS native-compiled ObjC probe
    "$TC/usr/bin/clang" -arch "$_ta" --target="$_tr" -O2 -fobjc-arc \
        $_extra_cflags --sysroot="$_sdk" -mmacos-version-min=11.0 \
        --ld-path="$TC/usr/bin/ld64" \
        -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
        -F"$_sys/System/Library/Frameworks" \
        -Wno-deprecated-declarations \
        "$OBJC_SRC" -framework Foundation -lobjc -lSystem \
        -o "$_sys/usr/local/bin/HB-P8-RT-2-objc-native"

    # Mode 2a: Unmodified stock-MacOSX.sdk host-compiled ObjC probe
    /usr/bin/clang -arch "$_ta" -O2 -fobjc-arc $_host_isa_flags \
        -mmacosx-version-min=11.0 -Wno-deprecated-declarations \
        -framework Foundation "$OBJC_SRC" \
        -o "$_sys/usr/local/bin/HB-P8-RT-2-objc-host"

    # Mode 2b: Unmodified stock-MacOSX.sdk host-compiled Swift 6 probe
    /usr/bin/swiftc -O -target "$_swift_target" \
        "$SWIFT_SRC" \
        -o "$_sys/usr/local/bin/HB-P8-RT-2-swift6-host"

    chmod 755 \
        "$_sys/usr/local/lib/libHB-P8-RT-2-dlopen.dylib" \
        "$_sys/usr/local/bin/HB-P8-RT-2-objc-native" \
        "$_sys/usr/local/bin/HB-P8-RT-2-objc-host" \
        "$_sys/usr/local/bin/HB-P8-RT-2-swift6-host"
}

stage_guest_cmds() {
    _root="$1"
    mkdir -p "$_root/usr/local/share"
    cat > "$_root/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P8-RT-2-GUEST: Mode 1 -- EdenOS-native ObjC probe ==="
/usr/local/bin/HB-P8-RT-2-objc-native /usr/local/lib/libHB-P8-RT-2-dlopen.dylib
RC1=$?
echo "P8-RT-2-GUEST native_objc_rc=$RC1"
[ "$RC1" -eq 0 ] || FAILS=$((FAILS + 1))

echo "=== P8-RT-2-GUEST: Mode 2a -- Stock MacOSX.sdk host ObjC probe ==="
/usr/local/bin/HB-P8-RT-2-objc-host /usr/local/lib/libHB-P8-RT-2-dlopen.dylib
RC2=$?
echo "P8-RT-2-GUEST host_objc_rc=$RC2"
[ "$RC2" -eq 0 ] || FAILS=$((FAILS + 1))

echo "=== P8-RT-2-GUEST: Mode 2b -- Stock MacOSX.sdk host Swift 6 probe ==="
/usr/local/bin/HB-P8-RT-2-swift6-host
RC3=$?
echo "P8-RT-2-GUEST host_swift6_rc=$RC3"
[ "$RC3" -eq 0 ] || FAILS=$((FAILS + 1))

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-RT-2-GUEST crash_corpses=$CORPSES"
[ "$CORPSES" = "0" ] || FAILS=$((FAILS + 1))

echo "P8-RT-2-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-RT-2-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_root/usr/local/share/gate-cmds.sh"
}

compare_guest_vs_host() {
    _arch="$1"
    _serial="$2"
    python3 - "$_arch" "$HOST_REF" "$_serial" << 'PYEOF'
import sys

arch, host_path, guest_path = sys.argv[1], sys.argv[2], sys.argv[3]

def parse_sections(path, prefix):
    sections = {}
    cur = None
    with open(path, "r", errors="replace") as f:
        for line in f:
            s = line.strip()
            if s.startswith(prefix):
                cur = s
                sections[cur] = {}
            elif cur and s.startswith("REF EXACT "):
                parts = s.split()
                if len(parts) >= 5:
                    sections[cur][parts[2]] = parts[4]
    return sections

host_sec = parse_sections(host_path, "=== HOST-")
guest_sec = parse_sections(guest_path, "=== P8-RT-2-GUEST: ")

host_objc = host_sec.get("=== HOST-OBJC ===", {})
host_swift = host_sec.get("=== HOST-SWIFT6 ===", {})
if not host_objc or not host_swift:
    print(f"FAIL [{arch}] missing host reference sections")
    sys.exit(1)

fails = 0
checks = [
    ("Mode1-ObjC", "=== P8-RT-2-GUEST: Mode 1 -- EdenOS-native ObjC probe ===", host_objc),
    ("Mode2a-ObjC", "=== P8-RT-2-GUEST: Mode 2a -- Stock MacOSX.sdk host ObjC probe ===", host_objc),
    ("Mode2b-Swift6", "=== P8-RT-2-GUEST: Mode 2b -- Stock MacOSX.sdk host Swift 6 probe ===", host_swift),
]
for label, key, expected in checks:
    got = guest_sec.get(key, {})
    for name, hval in expected.items():
        gval = got.get(name)
        if gval != hval:
            print(f"FAIL [{arch} {label}] {name}: guest={gval} host={hval}")
            fails += 1
        else:
            print(f"PARITY-OK [{arch} {label}] {name}={gval}")

if fails:
    print(f"FAIL [{arch}] parity failures={fails}")
    sys.exit(1)
print(f"OK [{arch}] ALL host-vs-guest parity checks passed (ObjC native + ObjC host + Swift 6 host)")
PYEOF
}

run_gate() {
    _arch="$1"
    _out="$OUT_BASE/$_arch"; mkdir -p "$_out"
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
    _stage="$_out/stage-root"
    rm -rf "$_stage"
    cp -cR "$_sys" "$_stage"
    rm -rf "$_stage/System/Library/dyld/dyld_shared_cache_"* \
           "$_stage/var/db/dyld/dyld_shared_cache_"*
    stage_guest_cmds "$_stage"
    sh "$ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
        --root "$_stage" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
    rm -rf "$_stage"
    release_lock

    echo "=== [$_arch] Cold-booting QEMU ==="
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
        "-device", "virtio-gpu-pci,xres=1280,yres=800",
    ]
else:
    argv = [
        qbin, "-M", "q35", "-cpu", "Penryn",
        "-m", "2G", "-accel", "tcg", "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={edk2_fd}",
        "-device", "virtio-gpu-pci,xres=1280,yres=800",
    ]

argv += [
    "-device", "virtio-keyboard-pci,id=vkbd",
    "-device", "virtio-tablet-pci,id=vtab",
    "-device", "virtio-mouse-pci,id=vmouse",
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
                p.stdin.write(b"sh /usr/local/share/gate-cmds.sh\n"); p.stdin.flush(); sent_cmd = True
            if "GATE-OK" in txt or "FAIL: P8-RT-2-GUEST" in txt or "panic(" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF

    if grep -q "panic(" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] kernel panic detected in $_out/serial.log" >&2
        tail -n 40 "$_out/serial.log" >&2
        exit 1
    fi
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] GATE-OK not reached in $_out/serial.log" >&2
        tail -n 60 "$_out/serial.log" >&2
        exit 1
    fi
    compare_guest_vs_host "$_arch" "$_out/serial.log"
    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] P8-RT-2 GATE PASS ==="
}

case "$ARCH_MODE" in
    arm64)
        audit_and_compile_arch arm64
        run_gate arm64
        ;;
    amd64)
        audit_and_compile_arch amd64
        run_gate amd64
        ;;
    both)
        audit_and_compile_arch arm64
        run_gate arm64
        audit_and_compile_arch amd64
        run_gate amd64
        ;;
    *)
        echo "Invalid --arch: $ARCH_MODE" >&2
        exit 2
        ;;
esac

echo "=== HB-P8-RT-2-objc-swift6-gate: ALL REQUESTED ARCHES PASSED ($ARCH_MODE) ==="
