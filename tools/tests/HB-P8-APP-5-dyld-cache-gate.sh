#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-APP-5-dyld-cache-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG)
# cold-boot verification gate for P8-APP-5:
#   - __isPlatformVersionAtLeast / __isOSVersionAtLeast / _availability_version_check
#   - LC_DYLD_CHAINED_FIXUPS + flat-lookup unsigned .node bundle + weak-import NULL
#   - FREEDOM dyld codesign no-op (no LC_CODE_SIGNATURE on test bundle)
#   - dyld_shared_cache_{arm64,x86_64} active mapping + 6x helper spawn (<300ms HVF)
#   - Binary hygiene (lipo -archs, otool -D, otool -L -- 0 host leaks)
#
# Usage:
#   sh tools/tests/HB-P8-APP-5-dyld-cache-gate.sh [--arch arm64|amd64|both]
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
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-APP-5}"
CCACHE_BIN=$(command -v ccache 2>/dev/null || true)
mkdir -p "$OUT_BASE" "$COORD" "$BUILD/ccache"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-APP-5 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }

check_hygiene() {
    _arch="$1"
    _sys="$2"
    _want="$3"
    echo "=== [$_arch] Binary hygiene & shared cache check ==="
    for rel in \
        usr/lib/dyld \
        usr/lib/system/libcompiler_rt.dylib \
        usr/lib/system/libxpc.dylib \
        usr/lib/libSystem.B.dylib \
        usr/local/bin/HB-P8-APP-5-probe \
        usr/local/bin/HB-P8-APP-5-helper \
        usr/local/lib/HB-P8-APP-5-addon.node; do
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
        if [ "$rel" != "usr/lib/dyld" ]; then
            _leaks=$( { otool -D "$f" | tail -n +2; otool -L "$f" | tail -n +2; } | grep -E "/opt/homebrew|/usr/local|/Users/|/Library/Developer" || true )
            if [ -n "$_leaks" ]; then
                echo "FAIL [$_arch] host path leak in $f: $_leaks" >&2
                exit 1
            fi
        fi
    done

    # Verify addon.node has LC_DYLD_CHAINED_FIXUPS and NO LC_CODE_SIGNATURE
    _addon="$_sys/usr/local/lib/HB-P8-APP-5-addon.node"
    if ! otool -l "$_addon" | grep -q "LC_DYLD_CHAINED_FIXUPS"; then
        echo "FAIL [$_arch] $_addon missing LC_DYLD_CHAINED_FIXUPS" >&2
        exit 1
    fi
    if otool -l "$_addon" | grep -q "LC_CODE_SIGNATURE"; then
        echo "FAIL [$_arch] $_addon unexpectedly has LC_CODE_SIGNATURE" >&2
        exit 1
    fi

    # Verify dyld_shared_cache file exists and has valid magic
    _cache="$_sys/System/Library/dyld/dyld_shared_cache_${_want}"
    if [ ! -s "$_cache" ]; then
        echo "FAIL [$_arch] missing or empty $_cache" >&2
        exit 1
    fi
    _magic=$(head -c 7 "$_cache")
    if [ "$_magic" != "dyld_v1" ]; then
        echo "FAIL [$_arch] bad shared cache magic in $_cache: $_magic" >&2
        exit 1
    fi

    echo "PASS [$_arch] hygiene.all_7_binaries_clean + chained_addon + shared_cache (arch=$_want, 0 host leaks)"
}

build_probes() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _tr="aarch64-apple-darwin19"; _want="arm64"
        _sys="$BUILD/sysroot-arm64"; _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
    else
        _tr="x86_64-apple-darwin19"; _want="x86_64"
        _sys="$BUILD/sysroot-amd64"; _sdk="$ROOT/out/amd64-sdk"
    fi
    mkdir -p "$_sys/usr/local/bin" "$_sys/usr/local/lib"
    echo "=== [$_arch] Compiling HB-P8-APP-5 probe, helper, and chained .node addon ==="
    unset MACOSX_DEPLOYMENT_TARGET
    export CCACHE_DIR="$BUILD/ccache"

    # 1. Main probe (exports napi_eden_host_add for flat dynamic_lookup)
    ${CCACHE_BIN:+"$CCACHE_BIN"} "$TC/usr/bin/clang" --target="$_tr" -O2 \
        -Wall -Wextra -Wno-deprecated-declarations \
        --sysroot="$_sys" -isystem "$_sdk/usr/include" -mmacos-version-min=10.15 \
        --ld-path="$TC/usr/bin/ld64" \
        -Wl,-export_dynamic \
        -L"$_sys/usr/lib" \
        -o "$_sys/usr/local/bin/HB-P8-APP-5-probe" \
        "$ROOT/tools/tests/HB-P8-APP-5-probe.c" \
        -lSystem
    chmod 755 "$_sys/usr/local/bin/HB-P8-APP-5-probe"

    # 2. Fast helper binary
    ${CCACHE_BIN:+"$CCACHE_BIN"} "$TC/usr/bin/clang" --target="$_tr" -O2 \
        -Wall -Wextra -Wno-deprecated-declarations \
        --sysroot="$_sys" -isystem "$_sdk/usr/include" -mmacos-version-min=10.15 \
        --ld-path="$TC/usr/bin/ld64" \
        -L"$_sys/usr/lib" \
        -o "$_sys/usr/local/bin/HB-P8-APP-5-helper" \
        "$ROOT/tools/tests/HB-P8-APP-5-helper.c" \
        -lSystem
    chmod 755 "$_sys/usr/local/bin/HB-P8-APP-5-helper"

    # 3. Unsigned MH_BUNDLE (.node) with LC_DYLD_CHAINED_FIXUPS + -undefined dynamic_lookup
    ${CCACHE_BIN:+"$CCACHE_BIN"} "$TC/usr/bin/clang" --target="$_tr" -O2 \
        -Wall -Wextra -Wno-deprecated-declarations \
        --sysroot="$_sys" -isystem "$_sdk/usr/include" -mmacos-version-min=10.15 \
        --ld-path="$TC/usr/bin/ld64" \
        -bundle -undefined dynamic_lookup -Wl,-fixup_chains \
        -L"$_sys/usr/lib" \
        -o "$_sys/usr/local/lib/HB-P8-APP-5-addon.node" \
        "$ROOT/tools/tests/HB-P8-APP-5-addon.c" \
        -lSystem
    codesign --remove-signature "$_sys/usr/local/lib/HB-P8-APP-5-addon.node" 2>/dev/null || true
    chmod 755 "$_sys/usr/local/lib/HB-P8-APP-5-addon.node"

    check_hygiene "$_arch" "$_sys" "$_want"
}

stage_guest_cmds() {
    _sys="$1"
    mkdir -p "$_sys/usr/local/share"
    cat > "$_sys/usr/local/share/p8-app-5-gate.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P8-APP-5-GUEST: Running dyld Chained Fixups / Availability / Shared Cache probe ==="
ls -lh /System/Library/dyld/ 2>/dev/null || true
/usr/local/bin/HB-P8-APP-5-probe
PRC=$?
if [ "$PRC" -ne 0 ]; then
    echo "FAIL: probe.rc=$PRC"
    FAILS=$((FAILS + 1))
fi

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-APP-5-GUEST crash_corpses=$CORPSES"
if [ "$CORPSES" != "0" ]; then
    FAILS=$((FAILS + 1))
fi

echo "P8-APP-5-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-APP-5-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/p8-app-5-gate.sh"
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

    echo "=== [$_arch] Cold-booting QEMU ==="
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
                p.stdin.write(b"sh /usr/local/share/p8-app-5-gate.sh\n"); p.stdin.flush(); sent_cmd = True
            if "GATE-OK" in txt or "FAIL: P8-APP-5-GUEST" in txt or "panic(" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF

    echo "=== [$_arch] Guest Gate Output ==="
    grep -E "PASS:|FAIL:|P8-APP-5-GUEST|GATE-OK|dyld_shared_cache|=== HB-P8-APP-5-probe" "$_out/serial.log" || true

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
    echo "=== [$_arch] HB-P8-APP-5-DYLD-CACHE-GATE PASS ==="
}

for a in $ARCHES; do
    build_probes "$a"
done

for a in $ARCHES; do
    run_gate "$a"
done

echo "HB-P8-APP-5-DYLD-CACHE-GATE-ALL-PASS"
