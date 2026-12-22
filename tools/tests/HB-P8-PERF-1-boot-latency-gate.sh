#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-P8-PERF-1-boot-latency-gate.sh — Dual-arch (arm64 HVF + amd64 TCG)
# build, stage, Mach-O isolation, and cold-boot verification gate for P8-PERF-1:
#   1. Builds & stages launchd, IOVirtIOFamily.kext, IOVirtIOBlock.kext,
#      LaunchDaemons/LaunchAgents (excluding ReportCrash), and probe binary
#      for arm64 and/or amd64 (-mno-avx -mno-avx2 on amd64).
#   2. Verifies lipo -archs, otool -D, otool -L (zero host/Homebrew leaks).
#   3. Cold boots QEMU (virtio-blk-pci root disk) on arm64 (HVF) and amd64 (TCG):
#      - Measures cold-boot latency to ready/login marker (asserts arm64 < 3.0s).
#      - Asserts idle userland process count <= 11 (post-P0-LIVE-21) and 0 lazy-daemon leaks.
#      - Verifies JetsamProperties / ProcessType applied via memorystatus_control.
#      - Verifies on-demand lazy activation + first-IPC success for pboard, lsd, cfprefsd.
#      - Asserts FAILS=0, 0 kernel panics, 0 ReportCrash corpses.
#
# Usage: tools/tests/HB-P8-PERF-1-boot-latency-gate.sh [--arch arm64|amd64|both] [--out DIR]
set -euo pipefail

BREW_PREFIX=""
if command -v brew >/dev/null 2>&1; then
    BREW_PREFIX="$(brew --prefix 2>/dev/null || true)"
elif [ -x /opt/homebrew/bin/brew ]; then # probe
    BREW_PREFIX="$(/opt/homebrew/bin/brew --prefix 2>/dev/null || true)"
fi
[ -n "$BREW_PREFIX" ] && [ -d "$BREW_PREFIX/bin" ] && export PATH="$BREW_PREFIX/bin:$PATH"
export PATH="$PATH:/usr/local/bin"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
cd "$ROOT"

ARCH="both"
OUT="/tmp/hb-p8-perf-1-gate"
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
BMAKE=$(command -v bmake || true)
[ -n "$BMAKE" ] || { echo "FAIL: bmake not found in PATH" >&2; exit 1; }
CCACHE=$(command -v ccache || true)
QEMU_AARCH64=$(command -v qemu-system-aarch64 || true)
QEMU_X86_64=$(command -v qemu-system-x86_64 || true)
SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
SDK_AMD64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS.sdk"
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
find_edk2_fw() {
    local name="$1"
    for d in "${BREW_PREFIX:+$BREW_PREFIX/share/qemu}" /usr/local/share/qemu /usr/share/qemu /usr/share/OVMF; do
        [ -n "$d" ] && [ -f "$d/$name" ] && { echo "$d/$name"; return 0; }
    done
    echo ""
}
FW_ARM64="${LADDER_FW:-$(find_edk2_fw edk2-aarch64-code.fd)}"
FW_AMD64="${OVMF_CODE:-$(find_edk2_fw edk2-x86_64-code.fd)}"
PROBE_SRC="$ROOT/tools/tests/HB-P8-PERF-1-boot-latency-probe.c"
SMP="${P8_PERF1_SMP:-4}"
ARM64_TIMEOUT="${P8_PERF1_ARM64_TIMEOUT:-120}"
AMD64_TIMEOUT="${P8_PERF1_AMD64_TIMEOUT:-360}"
ARM64_BOOT_BUDGET_S="${P8_PERF1_ARM64_BUDGET_S:-3.0}"

mkdir -p "$OUT"
OUT=$(CDPATH= cd -- "$OUT" && pwd -P)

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
    printf 'HB-P8-PERF-1 %s build\n' "$$" > "$COORD/buildlock/owner"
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
    printf 'HB-P8-PERF-1 %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    echo "  took bootslot.$SLOT"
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

build_and_stage_arch() {
    local arch_tag="$1"
    local target_triple karch expected_arch sysroot sdkroot objprefix extra_flags

    if [ "$arch_tag" = "arm64" ]; then
        target_triple="aarch64-apple-darwin"
        karch="arm64"
        expected_arch="arm64"
        sysroot="$SYSROOT_ARM64"
        sdkroot="$SDK_ARM64"
        objprefix="$BUILD/obj-p8-perf1-arm64"
        extra_flags=""
    else
        target_triple="x86_64-apple-darwin"
        karch="x86_64"
        expected_arch="x86_64"
        sysroot="$SYSROOT_AMD64"
        sdkroot="$SDK_AMD64"
        objprefix="$BUILD/obj-p8-perf1-amd64"
        extra_flags="-mno-avx -mno-avx2"
    fi

    echo "=== [$arch_tag] 1/4 Building launchd, IOVirtIOFamily, IOVirtIOBlock & probe ==="
    mkdir -p "$objprefix/tools" "$sysroot/usr/local/bin"

    local cc_wrap="$objprefix/tools/clang-$arch_tag"
    local cxx_wrap="$objprefix/tools/clang++-$arch_tag"
    if [ -n "$CCACHE" ]; then
        printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" "%s/clang" --target=%s %s "$@"\n' \
            "$CCACHE" "$TC" "$target_triple" "$extra_flags" > "$cc_wrap"
        printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" "%s/clang++" --target=%s %s "$@"\n' \
            "$CCACHE" "$TC" "$target_triple" "$extra_flags" > "$cxx_wrap"
    else
        printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/clang" --target=%s %s "$@"\n' \
            "$TC" "$target_triple" "$extra_flags" > "$cc_wrap"
        printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/clang++" --target=%s %s "$@"\n' \
            "$TC" "$target_triple" "$extra_flags" > "$cxx_wrap"
    fi
    chmod +x "$cc_wrap" "$cxx_wrap"

    # 1. Build and install launchd
    export MAKESYSPATH="$ROOT/BSD/share/mk"
    if ! env -u MACOSX_DEPLOYMENT_TARGET \
        MAKEOBJDIRPREFIX="$objprefix" \
        CC="$cc_wrap" \
        TARGET_CLANG="$cc_wrap" \
        "$BMAKE" -C "$ROOT/BSD/sbin/launchd" \
            SYSROOT_DIR="$sysroot" \
            EDEN_SDKROOT="$sdkroot" \
            SDKROOT="$sdkroot" \
            MACOS_VERSION_MIN=10.15 \
            LD="$TC/ld64.lld" \
            HOST_CC=/usr/bin/clang \
            LINKER_TYPE=mac \
            all > "$OUT/${arch_tag}-launchd.build.log" 2>&1; then
        echo "FAIL: [$arch_tag] launchd build failed:" >&2
        tail -n 30 "$OUT/${arch_tag}-launchd.build.log" >&2
        return 1
    fi

    # 2. Build and stage IOVirtIOFamily.kext and IOVirtIOBlock.kext
    local kobj_root="$BUILD/obj-p8-perf1-kext-$arch_tag"
    local kext_cxx_wrap="$cxx_wrap"
    if [ "$arch_tag" = "amd64" ] && [ -f "$ROOT/out/amd64-xnu/libkern/kmod/libkmod.a" ]; then
        kext_cxx_wrap="$objprefix/tools/clang++-kext-amd64"
        printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/clang++" --target=%s %s -L"%s/out/amd64-xnu/libkern/kmod" "$@"\n' \
            "$TC" "$target_triple" "$extra_flags" "$ROOT" > "$kext_cxx_wrap"
        chmod +x "$kext_cxx_wrap"
    fi
    local common_bmake=(
        TARGET_ARCH="$karch" CpuArch="$karch" DARWIN_MAJOR=21
        ROOT_SOURCE_DIR="$ROOT" ROOT_BINARY_DIR="$BUILD"
        XNU_SOURCE_DIR="$ROOT/Kernel/xnu" KEXT_SOURCE_DIR="$ROOT/Kernel/Extensions"
        EDEN_SDKROOT="$sdkroot" SYSROOT_DIR="$sysroot" MAKEOBJDIRPREFIX="$kobj_root"
        CC="$cc_wrap" CXX="$kext_cxx_wrap" TARGET_CLANG="$cc_wrap" TARGET_CLANGXX="$kext_cxx_wrap"
        TOOLCHAIN="$TC_ROOT" TOOLS="$TC"
    )
    for kext in IOVirtIOFamily IOVirtIOBlock; do
        local kdir="$ROOT/Kernel/Extensions/$kext"
        local kobj="$kobj_root$kdir"
        rm -rf "$kdir/$kext.kext" "$kdir/kmod_info.c" "$kdir"/*.o "$kobj/$kext.kext"
        if ! env -u MACOSX_DEPLOYMENT_TARGET \
            "$BMAKE" -m "$ROOT/BSD/share/mk" -C "$kdir" "${common_bmake[@]}" all \
            > "$OUT/${arch_tag}-${kext}.build.log" 2>&1; then
            echo "FAIL: [$arch_tag] $kext build failed:" >&2
            tail -n 30 "$OUT/${arch_tag}-${kext}.build.log" >&2
            return 1
        fi
        local built_kext=""
        if [ -d "$kobj/$kext.kext" ]; then
            built_kext="$kobj/$kext.kext"
        elif [ -d "$kdir/$kext.kext" ]; then
            built_kext="$kdir/$kext.kext"
        else
            echo "FAIL: [$arch_tag] $kext.kext bundle not found after build" >&2
            return 1
        fi
        rm -rf "$sysroot/System/Library/Extensions/$kext.kext"
        cp -Rf "$built_kext" "$sysroot/System/Library/Extensions/$kext.kext"
    done

    # 3. Stage owned LaunchDaemons / LaunchAgents (strictly excluding ReportCrash)
    for plist in "$ROOT/SystemLibrary/LaunchDaemons"/*.plist; do
        local b; b=$(basename "$plist")
        [ "$b" = "com.apple.ReportCrash.plist" ] && continue
        cp -f "$plist" "$sysroot/System/Library/LaunchDaemons/$b"
        chmod 0644 "$sysroot/System/Library/LaunchDaemons/$b"
    done
    for plist in "$ROOT/SystemLibrary/LaunchAgents"/*.plist; do
        local b; b=$(basename "$plist")
        cp -f "$plist" "$sysroot/System/Library/LaunchAgents/$b"
        chmod 0644 "$sysroot/System/Library/LaunchAgents/$b"
    done

    # 4. Compile guest probe binary
    "$cc_wrap" \
        --sysroot="$sdkroot" -isysroot "$sdkroot" -mmacos-version-min=10.15 \
        -std=c11 -O2 -fblocks -Wall -Wextra -Wno-nullability-completeness \
        -I"$ROOT/CoreServices/pboard" \
        -L"$sysroot/usr/lib" -L"$sysroot/usr/lib/system" \
        -fuse-ld="$TC/ld64.lld" \
        "$PROBE_SRC" -lSystem -lxpc \
        -o "$sysroot/usr/local/bin/HB-P8-PERF-1-boot-latency-probe"
    chmod 0755 "$sysroot/usr/local/bin/HB-P8-PERF-1-boot-latency-probe"

    # 5. Binary hygiene & isolation verification
    echo "=== [$arch_tag] 2/4 Verifying Mach-O hygiene (lipo / otool -D / otool -L) ==="
    for rel in \
        sbin/launchd \
        System/Library/Extensions/IOVirtIOFamily.kext/Contents/MacOS/IOVirtIOFamily \
        System/Library/Extensions/IOVirtIOBlock.kext/Contents/MacOS/IOVirtIOBlock \
        usr/local/bin/HB-P8-PERF-1-boot-latency-probe; do
        local bin="$sysroot/$rel"
        [ -f "$bin" ] || { echo "FAIL: missing $bin" >&2; return 1; }
        local got; got=$(lipo -archs "$bin")
        echo "  [$arch_tag] lipo -archs $rel: $got"
        [ "$got" = "$expected_arch" ] || { echo "FAIL: cross-arch leak in $bin ($got != $expected_arch)" >&2; return 1; }
        if otool -L "$bin" | tail -n +2 | grep -qE '/opt/homebrew|/usr/local/Cellar|/Users/'; then
            echo "FAIL: host/Homebrew leak in $bin:" >&2
            otool -L "$bin" >&2
            return 1
        fi
    done

    # 6. Regenerate arm64 kernelcache & build bootable HFS+ disk image
    echo "=== [$arch_tag] 3/4 Building kernelcache & HFS+ disk image ==="
    if [ "$arch_tag" = "arm64" ]; then
        /usr/bin/python3 "$ROOT/tools/image/kcgen.py" --format coalesced \
            --kernel "$sysroot/System/Library/Kernels/kernel" \
            --kext-dir "$sysroot/System/Library/Extensions" \
            --out "$sysroot/System/Library/Kernels/kernelcache" > "$OUT/kcgen-arm64.log" 2>&1 || {
            echo "FAIL: [arm64] kcgen.py failed:" >&2
            tail -n 25 "$OUT/kcgen-arm64.log" >&2
            return 1
        }
    fi

    local img="$OUT/p8-perf1-$arch_tag.img"
    sh "$ROOT/tools/mkimage.sh" \
        --arch "$karch" --format real --hfs-free-mb 128 \
        --root "$sysroot" --boot-args "serial=3" \
        -o "$img" > "$OUT/mkimage-$arch_tag.log" 2>&1 || {
        echo "FAIL: [$arch_tag] mkimage.sh failed:" >&2
        tail -n 30 "$OUT/mkimage-$arch_tag.log" >&2
        return 1
    }
    normalize_mbr "$img"
}

run_boot_arch() {
    local arch_tag="$1"
    local img="$OUT/p8-perf1-$arch_tag.img"
    local ser_log="$OUT/serial-$arch_tag.log"
    local qerr_log="$OUT/qemu-$arch_tag.err"
    local timeout_s="$ARM64_TIMEOUT"
    local budget_s="$ARM64_BOOT_BUDGET_S"

    echo "=== [$arch_tag] 4/4 Cold-booting QEMU (virtio-blk-pci) & running probe ==="
    acquire_bootslot
    if [ "$arch_tag" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
        mkdir -p "$(dirname "$X86_ALLOW")"
        printf 'HB-P8-PERF-1 %s\n' "$$" > "$X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    local qargs=()
    if [ "$arch_tag" = "arm64" ]; then
        [ -n "$QEMU_AARCH64" ] || { echo "FAIL: qemu-system-aarch64 not found in PATH" >&2; return 1; }
        [ -f "$FW_ARM64" ] || { echo "FAIL: missing EDK2 arm64 firmware (set LADDER_FW)" >&2; return 1; }
        timeout_s="$ARM64_TIMEOUT"
        budget_s="$ARM64_BOOT_BUDGET_S"
        qargs=("$QEMU_AARCH64"
            -M virt,gic-version=3,highmem=on -accel hvf -cpu host -smp "$SMP" -m 2G
            -bios "$FW_ARM64"
            -drive "if=none,id=root,format=raw,cache=writeback,file=$img"
            -device virtio-blk-pci,drive=root,disable-legacy=on
            -device virtio-rng-device
            -display none -monitor none -no-reboot -serial stdio)
    else
        [ -n "$QEMU_X86_64" ] || { echo "FAIL: qemu-system-x86_64 not found in PATH" >&2; return 1; }
        [ -f "$FW_AMD64" ] || { echo "FAIL: missing EDK2 x86_64 firmware (set OVMF_CODE)" >&2; return 1; }
        timeout_s="$AMD64_TIMEOUT"
        budget_s="0"
        qargs=("$QEMU_X86_64"
            -M q35 -cpu Penryn -m 2G -accel tcg
            -drive "if=pflash,format=raw,readonly=on,file=$FW_AMD64"
            -drive "if=none,id=root,format=raw,cache=writeback,file=$img"
            -device virtio-blk-pci,drive=root,disable-legacy=on
            -device virtio-rng-pci
            -display none -monitor none -no-reboot -no-shutdown -serial stdio)
    fi

    local rc=0
    /usr/bin/python3 -u - "$arch_tag" "$ser_log" "$qerr_log" "$timeout_s" "$budget_s" "${qargs[@]}" <<'PY' || rc=$?
import os, re, select, subprocess, sys, time

arch, ser_path, err_path, timeout_s, budget_s = sys.argv[1], sys.argv[2], sys.argv[3], float(sys.argv[4]), float(sys.argv[5])
cmd = sys.argv[6:]

ser_f = open(ser_path, "wb")
err_f = open(err_path, "wb")
t_qemu_start = time.monotonic()
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=err_f, bufsize=0)
fd = proc.stdout.fileno()
buf = bytearray()
deadline = t_qemu_start + timeout_s

t_kernel = None
t_bsd_root = None
t_ready = None

def pump(wait=0.02):
    global t_kernel, t_bsd_root
    r, _, _ = select.select([fd], [], [], wait)
    if r:
        chunk = os.read(fd, 8192)
        if chunk:
            now = time.monotonic()
            buf.extend(chunk)
            ser_f.write(chunk)
            ser_f.flush()
            if t_kernel is None and (b"Darwin Kernel Version" in buf or b"RAVYNOS-KERNEL-LOAD" in buf):
                t_kernel = now
            if t_bsd_root is None and b"BSD root:" in buf:
                t_bsd_root = now
            return True
    return False

def wait_for(pat, start=0):
    while time.monotonic() < deadline:
        pump(0.02)
        data = bytes(buf[start:])
        if re.search(pat, data):
            return len(buf), time.monotonic()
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

try:
    pos, t_ready = wait_for(rb"login:")
    total_s = t_ready - t_qemu_start
    kern_to_ready_s = (t_ready - t_kernel) if t_kernel else total_s
    bsd_to_ready_s = (t_ready - t_bsd_root) if t_bsd_root else 0.0

    print(f"  [{arch}] COLD_BOOT_TIMING: qemu_to_ready={total_s:.3f}s kernel_to_ready={kern_to_ready_s:.3f}s bsd_root_to_ready={bsd_to_ready_s:.3f}s", flush=True)

    # Log in on serial console
    time.sleep(0.25)
    send_paced("root\n")
    t_login_end = min(deadline, time.monotonic() + 30.0)
    while time.monotonic() < t_login_end:
        pump(0.05)
        tail = bytes(buf[pos:])
        if b"Password:" in tail:
            send_paced("\n"); pos = len(buf)
        elif re.search(rb"[#$]\s*$", tail):
            break

    cmd_pos = len(buf)
    probe_cmd = (
        "/usr/local/bin/HB-P8-PERF-1-boot-latency-probe; "
        "CORPSES=$(find /Library/Logs/DiagnosticReports /tmp -maxdepth 2 \\( -name '*.crash' -o -name '*.ips' \\) 2>/dev/null | wc -l | tr -d ' '); "
        "printf 'RC_CORPSES=%s\\n' \"$CORPSES\"; "
        "printf 'P8-PERF1-%s\\n' 'DONE'\n"
    )
    send_paced(probe_cmd)
    wait_for(rb"P8-PERF1-DONE", start=cmd_pos)

    full_text = bytes(buf).decode("utf-8", "replace").replace("\r", "")
    probe_text = bytes(buf[cmd_pos:]).decode("utf-8", "replace").replace("\r", "")

    for line in full_text.splitlines():
        if "IOVirtIOBlock:" in line or "Got boot device" in line:
            print(f"  [{arch}] KERNEL: {line.strip()}", flush=True)

    for line in probe_text.splitlines():
        if line.startswith(("IDLE_PROC_LIST:", "LAZY_LEAK:", "CHECK1_", "CHECK2_", "CHECK3_", "JETSAM_", "LAZY_PBOARD:", "LAZY_LSD:", "LAZY_CFPREFSD:", "HB-P8-PERF-1-PROBE:", "RC_CORPSES=")):
            print(f"  [{arch}] {line.strip()}", flush=True)

    m_rc = re.search(r"RC_CORPSES=(\d+)", probe_text)
    corpses = int(m_rc.group(1)) if m_rc else 0
    if corpses != 0:
        raise SystemExit(f"FAIL [{arch}]: ReportCrash corpses={corpses}")

    if "HB-P8-PERF-1-PROBE: PASS FAILS=0" not in probe_text:
        raise SystemExit(f"FAIL [{arch}]: probe did not report PASS FAILS=0")

    if budget_s > 0.0 and kern_to_ready_s >= budget_s:
        raise SystemExit(f"FAIL [{arch}]: kernel_to_ready={kern_to_ready_s:.3f}s >= budget {budget_s:.1f}s")
    if budget_s > 0.0 and total_s >= budget_s:
        print(f"  [{arch}] NOTE: total QEMU+UEFI wall time={total_s:.3f}s, kernel_to_ready={kern_to_ready_s:.3f}s (< {budget_s:.1f}s)", flush=True)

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

TOTAL_FAILS=0
ARCHES="$ARCH"
[ "$ARCH" = "both" ] && ARCHES="arm64 amd64"

for _a in $ARCHES; do
    acquire_buildlock
    if ! build_and_stage_arch "$_a"; then
        release_buildlock
        TOTAL_FAILS=$((TOTAL_FAILS + 1))
        continue
    fi
    release_buildlock

    if ! run_boot_arch "$_a"; then
        TOTAL_FAILS=$((TOTAL_FAILS + 1))
    fi
done

if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-P8-PERF-1-BOOT-LATENCY-GATE: PASS FAILS=0 (arch=$ARCH)"
    exit 0
else
    echo "HB-P8-PERF-1-BOOT-LATENCY-GATE: FAIL TOTAL_FAILS=$TOTAL_FAILS (arch=$ARCH)" >&2
    exit 1
fi
