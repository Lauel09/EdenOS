#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-OBS-2-coresymbolication-gate.sh -- Host-first + dual-arch (arm64 HVF + amd64 TCG)
# cold-boot verification gate for P8-OBS-2: PrivateFrameworks/CoreSymbolication.framework.
#
# Usage:
#   sh tools/tests/HB-P8-OBS-2-coresymbolication-gate.sh [--arch arm64|amd64|both] [--host-only]
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"

ARCH_MODE="both"
HOST_ONLY=0
while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        --host-only) HOST_ONLY=1; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both] [--host-only]" >&2; exit 2 ;;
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
[ -x "$TC/usr/bin/clang++" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
LOCK="$COORD/buildlock"
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-OBS-2}"
HOST_REF="$ROOT/tools/tests/HB-P8-OBS-2-host-ref.txt"
CCACHE_BIN=$(command -v ccache 2>/dev/null || true)
mkdir -p "$OUT_BASE/src" "$COORD" "$BUILD/ccache"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-OBS-2 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }

# ------------------------------------------------------------------------------
# 1. Deterministic C++ fixture sources (exact line numbers known & identical
#    across host, arm64, and amd64)
# ------------------------------------------------------------------------------
write_fixture_sources() {
    cat > "$OUT_BASE/src/fixture_target.cpp" << 'EOF'
#include <stdint.h>

#ifndef FIXTURE_SALT
#define FIXTURE_SALT 0
#endif

extern "C" {
__attribute__((noinline, used))
int fixture_c_add(int a, int b) {
    volatile int s = a + b + 7 + FIXTURE_SALT;
    return s;
}
}

namespace fixture_ns {
__attribute__((noinline, used))
int fixture_cpp_mul(int x, int y) {
    volatile int p = x * y + 3 + FIXTURE_SALT;
    return p;
}
}

int main(int argc, char **argv) {
    (void)argv;
    volatile int r = fixture_c_add(argc, 10) + fixture_ns::fixture_cpp_mul(argc, 4);
    return r & 0x7f;
}
EOF

    cat > "$OUT_BASE/src/decoy_target.cpp" << 'EOF'
#include <stdint.h>

extern "C" {
__attribute__((noinline, used))
int decoy_wrong_uuid_fn(int a, int b) {
    volatile int z = a - b + 99;
    return z;
}
}

int main(int argc, char **argv) {
    (void)argv;
    volatile int r = decoy_wrong_uuid_fn(argc, 1);
    return r & 0x7f;
}
EOF
}

# Compute relative offset of a symbol from __TEXT vmaddr inside a Mach-O binary
compute_offsets() {
    _bin="$1"
    _out_env="$2"
    python3 - "$_bin" "$_out_env" << 'PYEOF'
import re, subprocess, sys

bin_path, out_env = sys.argv[1], sys.argv[2]

# Parse __TEXT vmaddr via otool -l
ot = subprocess.check_output(["otool", "-l", bin_path], text=True)
text_vmaddr = None
in_text = False
for line in ot.splitlines():
    s = line.strip()
    if s == "segname __TEXT":
        in_text = True
    elif in_text and s.startswith("vmaddr "):
        text_vmaddr = int(s.split()[1], 16)
        break
assert text_vmaddr is not None, f"Could not find __TEXT vmaddr in {bin_path}"

# Parse symbol addresses via nm -n
nm_out = subprocess.check_output(["nm", "-n", bin_path], text=True)
c_addr = None
cpp_addr = None
for line in nm_out.splitlines():
    parts = line.split()
    if len(parts) >= 3:
        sym = parts[2]
        if sym == "_fixture_c_add":
            c_addr = int(parts[0], 16)
        elif sym == "__ZN10fixture_ns15fixture_cpp_mulEii":
            cpp_addr = int(parts[0], 16)

assert c_addr is not None and cpp_addr is not None, f"Missing fixture symbols in {bin_path}"
c_off = c_addr - text_vmaddr
cpp_off = cpp_addr - text_vmaddr

# Line 5 is 'int fixture_c_add(int a, int b) {', line 13 is 'int fixture_cpp_mul(int x, int y) {'
# Use dwarfdump on .dSYM if present to confirm the exact line number at function entry
dsym_bin = bin_path.replace("fixture_unstripped", "fixture_stripped_dsym.dSYM/Contents/Resources/DWARF/fixture_stripped_dsym")
c_line = 5
cpp_line = 13
try:
    dd_c = subprocess.check_output(["dwarfdump", "--lookup", hex(c_addr), dsym_bin], text=True, stderr=subprocess.DEVNULL)
    m = re.search(r"Line info:.*line (\d+)", dd_c)
    if m:
        c_line = int(m.group(1))
    dd_cpp = subprocess.check_output(["dwarfdump", "--lookup", hex(cpp_addr), dsym_bin], text=True, stderr=subprocess.DEVNULL)
    m2 = re.search(r"Line info:.*line (\d+)", dd_cpp)
    if m2:
        cpp_line = int(m2.group(1))
except Exception:
    pass

with open(out_env, "w") as f:
    f.write(f"C_OFF={hex(c_off)}\n")
    f.write(f"CPP_OFF={hex(cpp_off)}\n")
    f.write(f"C_LINE={c_line}\n")
    f.write(f"CPP_LINE={cpp_line}\n")
PYEOF
}

# Build the 4 fixture binaries for either host or an EdenOS target arch
build_fixtures() {
    _mode="$1"  # host | arm64 | amd64
    _dir="$2"
    rm -rf "$_dir"
    mkdir -p "$_dir"

    if [ "$_mode" = "host" ]; then
        _cxx="/usr/bin/clang++"
        _flags="-g -O0 -std=c++17"
        _ldflags=""
        _strip="/usr/bin/strip"
    elif [ "$_mode" = "arm64" ]; then
        _cxx="$TC/usr/bin/clang++"
        _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        _flags="--target=aarch64-apple-darwin19 --sysroot=$_sdk -mmacos-version-min=10.15 -g -O0 -std=c++17"
        _ldflags="--ld-path=$TC/usr/bin/ld64 -L$_sdk/usr/lib -L$BUILD/sysroot-arm64/usr/lib -lc++ -lSystem"
        _strip="/usr/bin/strip"
    else
        _cxx="$TC/usr/bin/clang++"
        _sdk="$ROOT/out/amd64-sdk"
        _flags="--target=x86_64-apple-darwin19 --sysroot=$_sdk -mmacos-version-min=10.15 -mno-avx -mno-avx2 -g -O0 -std=c++17"
        _ldflags="--ld-path=$TC/usr/bin/ld64 -L$_sdk/usr/lib -L$BUILD/sysroot-amd64/usr/lib -lc++ -lSystem"
        _strip="/usr/bin/strip"
    fi

    # Compile to .o first so dsymutil can read DWARF debug map objects
    MACOSX_DEPLOYMENT_TARGET= $_cxx $_flags -c "$OUT_BASE/src/fixture_target.cpp" -o "$_dir/fixture_target.o"
    MACOSX_DEPLOYMENT_TARGET= $_cxx $_flags "$_dir/fixture_target.o" $_ldflags -o "$_dir/fixture_unstripped"

    # Generate companion .dSYM for fixture_stripped_dsym
    cp "$_dir/fixture_unstripped" "$_dir/fixture_stripped_dsym"
    /usr/bin/dsymutil "$_dir/fixture_stripped_dsym" -o "$_dir/fixture_stripped_dsym.dSYM" >/dev/null 2>&1

    # Strip fixture_stripped_dsym and fixture_stripped_nodsym (preserving LC_FUNCTION_STARTS)
    $_strip "$_dir/fixture_stripped_dsym"
    cp "$_dir/fixture_stripped_dsym" "$_dir/fixture_stripped_nodsym"

    # Build a distinct-UUID stripped binary (no matching .dSYM anywhere) + wrong-UUID decoy .dSYM
    MACOSX_DEPLOYMENT_TARGET= $_cxx $_flags -DFIXTURE_SALT=1 -c "$OUT_BASE/src/fixture_target.cpp" -o "$_dir/fixture_mismatch.o"
    MACOSX_DEPLOYMENT_TARGET= $_cxx $_flags "$_dir/fixture_mismatch.o" $_ldflags -o "$_dir/fixture_uuid_mismatch"
    $_strip "$_dir/fixture_uuid_mismatch"

    MACOSX_DEPLOYMENT_TARGET= $_cxx $_flags -c "$OUT_BASE/src/decoy_target.cpp" -o "$_dir/decoy_target.o"
    MACOSX_DEPLOYMENT_TARGET= $_cxx $_flags "$_dir/decoy_target.o" $_ldflags -o "$_dir/decoy_target"
    /usr/bin/dsymutil "$_dir/decoy_target" -o "$_dir/decoy_target.dSYM" >/dev/null 2>&1

    cp -R "$_dir/decoy_target.dSYM" "$_dir/fixture_uuid_mismatch.dSYM"
    # Rename DWARF file inside mismatch bundle to match target basename so ONLY LC_UUID rejects it
    mv "$_dir/fixture_uuid_mismatch.dSYM/Contents/Resources/DWARF/decoy_target" \
       "$_dir/fixture_uuid_mismatch.dSYM/Contents/Resources/DWARF/fixture_uuid_mismatch"

    compute_offsets "$_dir/fixture_unstripped" "$_dir/offsets.env"
    rm -f "$_dir/fixture_target.o" "$_dir/fixture_mismatch.o" "$_dir/decoy_target.o" "$_dir/decoy_target"
    rm -rf "$_dir/decoy_target.dSYM"
}

# ------------------------------------------------------------------------------
# 2. Host-First Parity Reference
# ------------------------------------------------------------------------------
run_host_reference() {
    echo "=== [host] Building fixtures & probe against macOS CoreSymbolication.framework ==="
    _hdir="$OUT_BASE/host"
    mkdir -p "$_hdir"
    build_fixtures "host" "$_hdir/fixtures"

    /usr/bin/clang++ -x objective-c++ -std=c++17 -O2 -fblocks \
        -I"$ROOT/PrivateFrameworks/CoreSymbolication" \
        -F/System/Library/PrivateFrameworks \
        -framework CoreSymbolication -framework CoreFoundation \
        -o "$_hdir/HB-P8-OBS-2-coresymbolication-probe" \
        "$ROOT/tools/tests/HB-P8-OBS-2-coresymbolication-probe.mm"

    . "$_hdir/fixtures/offsets.env"
    echo "=== [host] Running probe (C_OFF=$C_OFF CPP_OFF=$CPP_OFF C_LINE=$C_LINE CPP_LINE=$CPP_LINE) ==="
    "$_hdir/HB-P8-OBS-2-coresymbolication-probe" \
        --unstripped "$_hdir/fixtures/fixture_unstripped" \
        --stripped-nodsym "$_hdir/fixtures/fixture_stripped_nodsym" \
        --stripped-dsym "$_hdir/fixtures/fixture_stripped_dsym" \
        --mismatch "$_hdir/fixtures/fixture_uuid_mismatch" \
        --c-off "$C_OFF" --cpp-off "$CPP_OFF" \
        --c-line "$C_LINE" --cpp-line "$CPP_LINE" > "$HOST_REF" || true
    cat "$HOST_REF"
    if grep -q "^FAIL:" "$HOST_REF" || ! grep -q "FAIL=0" "$HOST_REF"; then
        echo "FAIL [host] Host-first reference probe failed!" >&2
        exit 1
    fi
    echo "=== [host] Reference saved to $HOST_REF ==="
}

# ------------------------------------------------------------------------------
# 3. Binary Hygiene Check (per arch)
# ------------------------------------------------------------------------------
check_hygiene() {
    _arch="$1"
    _sys="$2"
    _want="$3"
    _cs="$_sys/System/Library/PrivateFrameworks/CoreSymbolication.framework/Versions/A/CoreSymbolication"
    _pr="$_sys/usr/local/bin/HB-P8-OBS-2-coresymbolication-probe"

    echo "=== [$_arch] Binary hygiene check ==="
    for f in "$_cs" "$_pr"; do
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

    _id_cs=$(otool -D "$_cs" | tail -n +2 | tr -d '[:space:]')
    if [ "$_id_cs" != "/System/Library/PrivateFrameworks/CoreSymbolication.framework/Versions/A/CoreSymbolication" ]; then
        echo "FAIL [$_arch] CoreSymbolication install_name=$_id_cs" >&2
        exit 1
    fi

    _llvm_leaks=$(nm -gU "$_cs" | grep -iE "llvm|__ZN|__ZT" || true)
    if [ -n "$_llvm_leaks" ]; then
        echo "FAIL [$_arch] leaked LLVM/C++ symbols in CoreSymbolication: $_llvm_leaks" >&2
        exit 1
    fi
    _exp_cnt=$(nm -gU "$_cs" | wc -l | tr -d ' ')
    if [ "$_exp_cnt" -lt 50 ]; then
        echo "FAIL [$_arch] too few exported symbols in CoreSymbolication: $_exp_cnt" >&2
        exit 1
    fi
    echo "PASS [$_arch] hygiene.coresymbolication_and_probe_clean (arch=$_want, exports=$_exp_cnt, 0 host leaks, 0 LLVM leaks)"
}

# ------------------------------------------------------------------------------
# 4. Build & Stage Target Probe + Fixtures into Sysroot
# ------------------------------------------------------------------------------
build_and_stage_target() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _tr="aarch64-apple-darwin19"; _want="arm64"
        _sys="$BUILD/sysroot-arm64"; _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        _arch_flags=""
    else
        _tr="x86_64-apple-darwin19"; _want="x86_64"
        _sys="$BUILD/sysroot-amd64"; _sdk="$ROOT/out/amd64-sdk"
        _arch_flags="-mno-avx -mno-avx2"
    fi

    # Ensure CoreSymbolication.framework is built and staged
    if [ ! -f "$_sys/System/Library/PrivateFrameworks/CoreSymbolication.framework/Versions/A/CoreSymbolication" ]; then
        make -C "$ROOT/PrivateFrameworks/CoreSymbolication" ARCH="$_arch"
    fi

    mkdir -p "$_sys/usr/local/bin" "$_sys/usr/local/share"
    echo "=== [$_arch] Building fixtures & staging into $_sys/usr/local/share/p8-obs-2-fixtures ==="
    build_fixtures "$_arch" "$_sys/usr/local/share/p8-obs-2-fixtures"

    echo "=== [$_arch] Compiling HB-P8-OBS-2-coresymbolication-probe ==="
    unset MACOSX_DEPLOYMENT_TARGET
    export CCACHE_DIR="$BUILD/ccache"
    ${CCACHE_BIN:+"$CCACHE_BIN"} "$TC/usr/bin/clang++" --target="$_tr" -x objective-c++ -std=c++17 -O2 \
        -fblocks --sysroot="$_sdk" -mmacos-version-min=10.15 $_arch_flags \
        -I"$ROOT/PrivateFrameworks/CoreSymbolication" \
        --ld-path="$TC/usr/bin/ld64" \
        -F"$_sys/System/Library/PrivateFrameworks" \
        -F"$_sys/System/Library/Frameworks" \
        -L"$_sdk/usr/lib" -L"$_sys/usr/lib" \
        -o "$_sys/usr/local/bin/HB-P8-OBS-2-coresymbolication-probe" \
        "$ROOT/tools/tests/HB-P8-OBS-2-coresymbolication-probe.mm" \
        -framework CoreSymbolication -framework CoreFoundation -lc++ -lSystem
    chmod 755 "$_sys/usr/local/bin/HB-P8-OBS-2-coresymbolication-probe"

    check_hygiene "$_arch" "$_sys" "$_want"
}

stage_guest_cmds() {
    _sys="$1"
    mkdir -p "$_sys/usr/local/share"
    cat > "$_sys/usr/local/share/p8-obs-2-gate.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

pass() { echo "PASS: $1"; }
fail() { echo "FAIL: $1"; FAILS=$((FAILS + 1)); }

FDIR="/usr/local/share/p8-obs-2-fixtures"
. "$FDIR/offsets.env"

echo "=== P8-OBS-2-GUEST: Running HB-P8-OBS-2-coresymbolication-probe ==="
/usr/local/bin/HB-P8-OBS-2-coresymbolication-probe \
    --unstripped "$FDIR/fixture_unstripped" \
    --stripped-nodsym "$FDIR/fixture_stripped_nodsym" \
    --stripped-dsym "$FDIR/fixture_stripped_dsym" \
    --mismatch "$FDIR/fixture_uuid_mismatch" \
    --c-off "$C_OFF" --cpp-off "$CPP_OFF" \
    --c-line "$C_LINE" --cpp-line "$CPP_LINE"
PRC=$?
if [ "$PRC" -eq 0 ]; then
    pass "guest.probe_exit0"
else
    fail "guest.probe_exit0 (rc=$PRC)"
fi

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-OBS-2-GUEST crash_corpses=$CORPSES"
if [ "$CORPSES" = "0" ]; then
    pass "guest.zero_crash_corpses"
else
    fail "guest.zero_crash_corpses (count=$CORPSES)"
fi

echo "P8-OBS-2-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-OBS-2-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/p8-obs-2-gate.sh"
}

# ------------------------------------------------------------------------------
# 5. Cold-Boot QEMU Gate & Host-vs-Guest Parity Diff
# ------------------------------------------------------------------------------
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
                p.stdin.write(b"sh /usr/local/share/p8-obs-2-gate.sh\n"); p.stdin.flush(); sent_cmd = True
            if "GATE-OK" in txt or "FAIL: P8-OBS-2-GUEST" in txt or "panic(" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF

    echo "=== [$_arch] Guest Gate Output ==="
    tr -d '\r' < "$_out/serial.log" | grep -E "^(PASS:|FAIL:|PROBE_SUMMARY|P8-OBS-2-GUEST|GATE-OK)" || true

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

    # Verify exact per-check parity against host reference
    tr -d '\r' < "$_out/serial.log" | grep -E "^(PASS:|FAIL:|PROBE_SUMMARY)" | grep -v "guest\." > "$_out/guest-probe.txt"
    if ! diff -u "$HOST_REF" "$_out/guest-probe.txt"; then
        echo "FAIL [$_arch] Guest probe output differs from host reference $HOST_REF" >&2
        cleanup_gate
        exit 1
    fi
    echo "PASS [$_arch] parity.matches_host_ref_100pct"

    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P8-OBS-2-CORESYMBOLICATION-GATE PASS ==="
}

write_fixture_sources
run_host_reference

if [ "$HOST_ONLY" = "1" ]; then
    echo "HB-P8-OBS-2-HOST-REF-PASS"
    exit 0
fi

for a in $ARCHES; do
    build_and_stage_target "$a"
done

for a in $ARCHES; do
    run_gate "$a"
done

echo "HB-P8-OBS-2-CORESYMBOLICATION-GATE-ALL-PASS"
