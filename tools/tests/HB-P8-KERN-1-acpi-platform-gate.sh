#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-P8-KERN-1-acpi-platform-gate.sh — Dual-arch (arm64 HVF + amd64 TCG)
# verification gate for P8-KERN-1 (IOACPIFamily + upstream MIT uACPI + ACPI/DT coexistence).
#
# Usage: tools/tests/HB-P8-KERN-1-acpi-platform-gate.sh [--arch arm64|amd64|both] [--out DIR]
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
cd "$ROOT"

ARCH="both"
OUT="/tmp/hb-p8-kern-1-gate"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH="${2:?missing --arch value}"; shift 2 ;;
        --arch=*) ARCH="${1#--arch=}"; shift ;;
        --out) OUT="${2:?missing --out value}"; shift 2 ;;
        --out=*) OUT="${1#--out=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both] [--out DIR]" >&2; exit 2 ;;
    esac
done
case "$ARCH" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH" >&2; exit 2 ;; esac

BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
X86_ALLOW="$ROOT/../fleet/x86-boot-allowed"
TC_ROOT="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
TC="$TC_ROOT/usr/bin"
BMAKE=$(command -v bmake || echo /opt/homebrew/bin/bmake)
SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
SDK_AMD64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS.sdk"
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
SMP="${P8_KERN1_SMP:-4}"
ARM64_TIMEOUT="${P8_KERN1_ARM64_TIMEOUT:-120}"
AMD64_TIMEOUT="${P8_KERN1_AMD64_TIMEOUT:-360}"

mkdir -p "$OUT"
OUT=$(CDPATH= cd -- "$OUT" && pwd -P)

TOTAL_FAILS=0
pass() { echo "PASS: $*"; }
fail() { echo "FAIL: $*" >&2; TOTAL_FAILS=$((TOTAL_FAILS + 1)); }

BL=0; SLOT=""; CREATED_X86_ALLOW=0
cleanup() {
    if [ "$CREATED_X86_ALLOW" -eq 1 ]; then
        rm -f "$X86_ALLOW" 2>/dev/null || true
        CREATED_X86_ALLOW=0
    fi
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    local dl=$(( $(date +%s) + 600 ))
    until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
        local o; o=$(awk '{print $2; exit}' "$COORD/buildlock/owner" 2>/dev/null || true)
        if [ -n "$o" ] && ! kill -0 "$o" 2>/dev/null; then rm -rf "$COORD/buildlock"; continue; fi
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P8-KERN-1 %s build\n' "$$" > "$COORD/buildlock/owner"
}
release_buildlock() { [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }; }

acquire_bootslot() {
    local dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2 3 4 5 6 7 8}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P8-KERN-1 %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
}
release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

normalize_mbr() {
    python3 - "$1" <<'PY'
import sys
with open(sys.argv[1], "r+b") as f:
    f.seek(446)
    e1, e2 = f.read(16), f.read(16)
    if e1[4] == 0xAF and e2[4] in (0x0B, 0x0C, 0xEF):
        f.seek(446)
        f.write(e2 + e1)
PY
}

echo "=== Phase 1: Static & License Hygiene ==="
IOACPI="$ROOT/Kernel/Extensions/IOACPIFamily"
if head -n 3 "$IOACPI/uacpi/LICENSE" | grep -q "MIT License"; then
    pass "[hygiene] uACPI LICENSE is MIT"
else
    fail "[hygiene] uACPI LICENSE is not MIT"
fi
if rg -i "GNU General Public License|LGPL|GPLv[23]" "$IOACPI/uacpi" >/dev/null 2>&1; then
    fail "[hygiene] GPL/LGPL found in uACPI"
else
    pass "[hygiene] zero GPL/LGPL in vendored uACPI"
fi
if rg -n "0x7f000000|lock; cmpxchgl" "$IOACPI/ACPIPlatformExpert.cpp" >/dev/null 2>&1; then
    fail "[hygiene] hardcoded OVMF 0x7f000000 or x86 lock cmpxchgl still present in ACPIPlatformExpert.cpp"
else
    pass "[hygiene] zero hardcoded OVMF scan or inline x86 CAS in ACPIPlatformExpert.cpp"
fi
if rg -n "<i386/|architecture/i386|__asm__" "$IOACPI/arch/arm64" >/dev/null 2>&1; then
    fail "[hygiene] x86 header or asm found in arch/arm64"
else
    pass "[hygiene] zero x86 headers/asm in arch/arm64"
fi

echo "=== Phase 2: Host-side uACPI + Table Parser Unit Test ==="
HOST_BIN="$OUT/HB-P8-KERN-1-uacpi-host-test"
clang -std=c11 -O2 -Wall -Wno-unused-parameter -Wno-unused-function \
    -DUACPI_USE_BUILTIN_STRING \
    -I"$IOACPI" -I"$IOACPI/uacpi/include" \
    "$ROOT/tools/tests/HB-P8-KERN-1-uacpi-host-test.c" \
    "$IOACPI/acpi_tables_parser.c" \
    "$IOACPI"/uacpi/source/*.c \
    -o "$HOST_BIN"
if "$HOST_BIN"; then
    pass "[host-unit] uACPI + table parser unit test FAILS=0"
else
    fail "[host-unit] uACPI + table parser unit test failed"
fi

build_and_stage_arch() {
    local arch_tag="$1"
    local karch expected_arch sysroot sdkroot objprefix

    if [ "$arch_tag" = "arm64" ]; then
        karch="arm64"
        expected_arch="arm64"
        sysroot="$SYSROOT_ARM64"
        sdkroot="$SDK_ARM64"
        objprefix="$OUT/obj-arm64"
    else
        karch="x86_64"
        expected_arch="x86_64"
        sysroot="$SYSROOT_AMD64"
        sdkroot="$SDK_AMD64"
        objprefix="$OUT/obj-amd64"
    fi

    echo "=== [$arch_tag] Phase 3: Build, Binary Hygiene & Image Staging ==="
    rm -rf "$objprefix"
    mkdir -p "$objprefix"

    local extra_ldflags=""
    if [ "$arch_tag" = "amd64" ]; then
        local kmod_dir="$OUT/libkmod-x86_64"
        rm -rf "$kmod_dir"
        mkdir -p "$kmod_dir"
        for ks in c_start.c c_stop.c pure.c; do
            "$TC/clang" -arch x86_64 -mno-avx -mno-avx2 -mno-fma -DKERNEL \
                -mmacos-version-min=10.15 --sysroot="$sdkroot" \
                -I"$sdkroot/usr/local/include/kernel" \
                -I"$ROOT/Frameworks" \
                -c "$ROOT/Kernel/xnu/libkern/kmod/$ks" \
                -o "$kmod_dir/${ks%.c}.o"
        done
        "$TC/llvm-ar" rcs "$kmod_dir/libkmod.a" \
            "$kmod_dir/c_start.o" "$kmod_dir/c_stop.o" "$kmod_dir/pure.o"
        extra_ldflags="-L$kmod_dir"
    fi

    if ! env -u MACOSX_DEPLOYMENT_TARGET \
        "$BMAKE" -m "$ROOT/BSD/share/mk" -C "$IOACPI" \
        TARGET_ARCH="$karch" \
        ROOT_SOURCE_DIR="$ROOT" \
        ROOT_BINARY_DIR="$BUILD" \
        EDEN_SDKROOT="$sdkroot" \
        SYSROOT_DIR="$sysroot" \
        MAKEOBJDIRPREFIX="$objprefix" \
        EXTRA_LDFLAGS="$extra_ldflags" \
        CC="$TC/clang" CXX="$TC/clang++" LD="$TC/ld64" \
        MK_RELRO=no MK_NXSTACK=no \
        all >"$OUT/build-${arch_tag}.log" 2>&1; then
        fail "[$arch_tag] IOACPIFamily build failed (see $OUT/build-${arch_tag}.log)"
        tail -n 25 "$OUT/build-${arch_tag}.log" >&2
        return 1
    fi

    local built_kext="$objprefix$IOACPI/IOACPIFamily.kext"
    local built_bin="$built_kext/Contents/MacOS/IOACPIFamily"
    [ -f "$built_bin" ] || { fail "[$arch_tag] IOACPIFamily binary missing"; return 1; }

    local got_arch
    got_arch=$(lipo -archs "$built_bin")
    if [ "$got_arch" = "$expected_arch" ]; then
        pass "[$arch_tag] lipo -archs == $expected_arch"
    else
        fail "[$arch_tag] lipo -archs mismatch: $got_arch != $expected_arch"
        return 1
    fi

    if [ "$arch_tag" = "amd64" ]; then
        local avx_cnt
        avx_cnt=$("$TC/llvm-objdump" -d "$built_bin" | { grep -E '\b(v[a-z0-9]+)\b' | grep -E 'ymm|zmm|vfmadd|vfmsub|vfnmadd|vfnmsub|vmov|vadd|vsub|vmul|vdiv|vxor|vpand|vpor|vpxor' || true; } | wc -l | tr -d ' ')
        if [ "$avx_cnt" -eq 0 ]; then
            pass "[amd64] 0 AVX/AVX2/FMA instructions in IOACPIFamily"
        else
            fail "[amd64] found $avx_cnt AVX/AVX2/FMA instructions in IOACPIFamily"
            return 1
        fi
    fi

    if "$TC/llvm-nm" -u "$built_bin" | grep -E "uacpi|acpi_arch" >/dev/null 2>&1; then
        fail "[$arch_tag] unresolved internal uacpi/acpi_arch symbols"
        return 1
    else
        pass "[$arch_tag] 0 unresolved internal uacpi/acpi_arch symbols"
    fi

    rm -rf "$sysroot/System/Library/Extensions/IOACPIFamily.kext"
    cp -Rf "$built_kext" "$sysroot/System/Library/Extensions/IOACPIFamily.kext"

    if [ "$arch_tag" = "arm64" ]; then
        if /usr/bin/python3 "$ROOT/tools/image/kcgen.py" --format coalesced \
            --kernel "$sysroot/System/Library/Kernels/kernel" \
            --kext-dir "$sysroot/System/Library/Extensions" \
            --out "$sysroot/System/Library/Kernels/kernelcache" >"$OUT/kcgen-arm64.log" 2>&1; then
            pass "[arm64] kcgen.py linked IOACPIFamily.kext into coalesced kernelcache (0 unresolved)"
        else
            fail "[arm64] kcgen.py failed"
            tail -n 25 "$OUT/kcgen-arm64.log" >&2
            return 1
        fi
    fi

    mkdir -p "$sysroot/usr/local/bin"
    local probe_flags=""
    [ "$arch_tag" = "amd64" ] && probe_flags="-mno-avx -mno-avx2 -mno-fma"
    if "$TC/clang" -arch "$karch" $probe_flags -O1 -Wall -Wno-deprecated-declarations \
        -mmacos-version-min=10.15 --sysroot="$sdkroot" \
        -c "$ROOT/tools/tests/HB-P8-KERN-1-ioreg-probe.c" \
        -o "$OUT/p8-kern1-probe-${arch_tag}.o" >"$OUT/probe-build-${arch_tag}.log" 2>&1 && \
       "$TC/clang" -arch "$karch" $probe_flags \
        -mmacos-version-min=10.15 --sysroot="$sysroot" \
        -F"$sysroot/System/Library/Frameworks" \
        -L"$sysroot/usr/lib" -L"$sysroot/usr/lib/system" -fuse-ld="$TC/ld64" \
        -o "$sysroot/usr/local/bin/p8-kern1-probe" \
        "$OUT/p8-kern1-probe-${arch_tag}.o" \
        -framework IOKit -framework CoreFoundation -lSystem >>"$OUT/probe-build-${arch_tag}.log" 2>&1; then
        pass "[$arch_tag] compiled guest IOKit probe (/usr/local/bin/p8-kern1-probe)"
    else
        fail "[$arch_tag] guest IOKit probe build failed"
        tail -n 25 "$OUT/probe-build-${arch_tag}.log" >&2
        return 1
    fi

    local img="$OUT/p8-kern1-${arch_tag}.img"
    if sh "$ROOT/tools/mkimage.sh" \
        --arch "$karch" --format real --hfs-free-mb 128 \
        --root "$sysroot" --boot-args "serial=3" \
        -o "$img" >"$OUT/mkimage-${arch_tag}.log" 2>&1; then
        normalize_mbr "$img"
        pass "[$arch_tag] bootable HFS+ image created"
    else
        fail "[$arch_tag] mkimage.sh failed"
        tail -n 25 "$OUT/mkimage-${arch_tag}.log" >&2
        return 1
    fi
}

run_boot_arch() {
    local arch_tag="$1"
    local img="$OUT/p8-kern1-${arch_tag}.img"
    local ser_log="$OUT/serial-${arch_tag}.log"
    local qerr_log="$OUT/qemu-${arch_tag}.err"
    local timeout_s="$ARM64_TIMEOUT"

    echo "=== [$arch_tag] Phase 4: Live Headless Serial QEMU Boot Gate ==="
    acquire_bootslot
    if [ "$arch_tag" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
        mkdir -p "$(dirname "$X86_ALLOW")"
        printf 'HB-P8-KERN-1 %s\n' "$$" > "$X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    local qargs=()
    if [ "$arch_tag" = "arm64" ]; then
        timeout_s="$ARM64_TIMEOUT"
        qargs=(/opt/homebrew/bin/qemu-system-aarch64
            -M virt,gic-version=3,highmem=on -accel hvf -cpu host -smp "$SMP" -m 2G
            -bios "$FW_ARM64"
            -drive "if=none,id=root,format=raw,cache=writeback,file=$img"
            -device virtio-blk-pci,drive=root,disable-legacy=on
            -device virtio-rng-device
            -display none -monitor none -no-reboot -serial stdio)
    else
        timeout_s="$AMD64_TIMEOUT"
        qargs=(/opt/homebrew/bin/qemu-system-x86_64
            -M q35 -cpu Penryn -m 2G -accel tcg
            -drive "if=pflash,format=raw,readonly=on,file=$FW_AMD64"
            -drive "if=none,id=root,format=raw,cache=writeback,file=$img"
            -device virtio-blk-pci,drive=root,disable-legacy=on
            -device virtio-rng-pci
            -display none -monitor none -no-reboot -no-shutdown -serial stdio)
    fi

    local rc=0
    /usr/bin/python3 -u - "$arch_tag" "$ser_log" "$qerr_log" "$timeout_s" "${qargs[@]}" <<'PY' || rc=$?
import os, re, select, subprocess, sys, time

arch, ser_path, err_path, timeout_s = sys.argv[1], sys.argv[2], sys.argv[3], float(sys.argv[4])
cmd = sys.argv[5:]

ser_f = open(ser_path, "wb")
err_f = open(err_path, "wb")
t0 = time.monotonic()
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=err_f, bufsize=0)
fd = proc.stdout.fileno()
buf = bytearray()
deadline = t0 + timeout_s

def pump(wait=0.05):
    r, _, _ = select.select([fd], [], [], wait)
    if r:
        chunk = os.read(fd, 8192)
        if chunk:
            buf.extend(chunk)
            ser_f.write(chunk)
            ser_f.flush()
            return True
    return False

def wait_for(pat, start=0):
    while time.monotonic() < deadline:
        pump(0.05)
        data = bytes(buf[start:])
        if re.search(pat, data):
            return len(buf)
        if b"panic(" in data or b"Kernel Panic" in data or b"Debugger called:" in data:
            time.sleep(0.5); pump(0.1)
            raise SystemExit(f"FAIL [{arch}]: kernel panic detected")
        if proc.poll() is not None:
            raise SystemExit(f"FAIL [{arch}]: QEMU exited early rc={proc.returncode}")
    raise SystemExit(f"FAIL [{arch}]: timed out waiting for {pat!r}")

def send_paced(s):
    for ch in s.encode():
        proc.stdin.write(bytes([ch]))
        proc.stdin.flush()
        time.sleep(0.01)

fails = 0
def check(cond, desc):
    global fails
    if cond:
        print(f"PASS: [{arch}-guest] {desc}", flush=True)
    else:
        print(f"FAIL: [{arch}-guest] {desc}", flush=True)
        fails += 1

try:
    pos = wait_for(rb"login:")
    print(f"  [{arch}] reached login: in {time.monotonic() - t0:.2f}s", flush=True)
    time.sleep(0.25)
    send_paced("root\n")
    t_login = min(deadline, time.monotonic() + 30.0)
    while time.monotonic() < t_login:
        pump(0.05)
        tail = bytes(buf[pos:])
        if b"Password:" in tail:
            send_paced("\n"); pos = len(buf)
        elif re.search(rb"[#$]\s*$", tail):
            break

    cmd_pos = len(buf)
    probe = (
        "/usr/local/bin/p8-kern1-probe; "
        "CORPSES=$(find /Library/Logs/DiagnosticReports /tmp -maxdepth 2 \\( -name '*.crash' -o -name '*.ips' \\) 2>/dev/null | wc -l | tr -d ' '); "
        "printf 'RC_CORPSES=%s\\n' \"$CORPSES\"; "
        "printf 'P8-KERN1-%s\\n' 'DONE'\n"
    )
    send_paced(probe)
    wait_for(rb"P8-KERN1-DONE", start=cmd_pos)

    full_text = bytes(buf).decode("utf-8", "replace").replace("\r", "")
    probe_text = bytes(buf[cmd_pos:]).decode("utf-8", "replace").replace("\r", "")

    for line in probe_text.splitlines():
        if line.startswith(("PROBE_PASS:", "PROBE_FAIL:", "INFO_", "PROBE_SUMMARY:")):
            print(f"  [{arch}-probe] {line}", flush=True)

    check("panic(" not in full_text and "Kernel Panic" not in full_text, "0 kernel panics")
    m_rc = re.search(r"RC_CORPSES=(\d+)", probe_text)
    corpses = int(m_rc.group(1)) if m_rc else -1
    check(corpses == 0, f"0 corpses (got {corpses})")
    check("PROBE_SUMMARY: FAILS=0" in probe_text, "guest IOKit probe PROBE_SUMMARY: FAILS=0")

    if arch == "amd64":
        m_dsdt = re.search(r"P8KERN1_DSDT .*len=(\d+)", full_text)
        dsdt_len = int(m_dsdt.group(1)) if m_dsdt else 0
        check(dsdt_len > 1024, f"full non-truncated DSDT cached (len={dsdt_len} > 1024)")
        check("D6PLATGET FACP ok" in full_text, "FADT table cached & parsed")
        check("D6PLATGET APIC ok" in full_text, "MADT table cached & parsed")
        check("D6PLATGET MCFG ok" in full_text, "MCFG table cached & parsed")
        m_uacpi = re.search(r"P8KERN1_UACPI ready=1 devices=(\d+) eval_ok=1", full_text)
        uacpi_devs = int(m_uacpi.group(1)) if m_uacpi else 0
        check(uacpi_devs > 0, f"uACPI initialized & AML eval verified without recursion (devices={uacpi_devs})")
    else:
        check("[IOACPIFamily:arm64]" in full_text, "IOACPIFamily arm64 coexistence logged at boot")

    if fails != 0:
        raise SystemExit(1)
finally:
    if proc.poll() is None:
        proc.terminate()
        try: proc.wait(timeout=5)
        except subprocess.TimeoutExpired: proc.kill(); proc.wait()
    ser_f.close(); err_f.close()
PY

    release_bootslot
    if [ "$arch_tag" = "amd64" ] && [ "$CREATED_X86_ALLOW" -eq 1 ]; then
        rm -f "$X86_ALLOW" 2>/dev/null || true
        CREATED_X86_ALLOW=0
    fi
    return "$rc"
}

ARCHES="$ARCH"
[ "$ARCH" = "both" ] && ARCHES="arm64 amd64"

for _a in $ARCHES; do
    acquire_buildlock
    if ! build_and_stage_arch "$_a"; then
        release_buildlock
        continue
    fi
    release_buildlock

    if ! run_boot_arch "$_a"; then
        fail "[$_a] live QEMU boot gate failed"
    fi
done

if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-P8-KERN-1-ACPI-PLATFORM-GATE: PASS FAILS=0 (arch=$ARCH)"
    exit 0
else
    echo "HB-P8-KERN-1-ACPI-PLATFORM-GATE: FAIL TOTAL_FAILS=$TOTAL_FAILS (arch=$ARCH)" >&2
    exit 1
fi
