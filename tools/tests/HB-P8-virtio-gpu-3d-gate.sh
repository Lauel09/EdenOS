#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-virtio-gpu-3d-gate.sh -- Cold-boot dual-arch (arm64 HVF + amd64 TCG)
# verification gate for P8-GPU-2:
#   - Mesa 24.3.4 Venus Vulkan 1.3 ICD (libvulkan_virtio.dylib + vn_renderer_eden.c)
#   - Unified Vulkan 1.3 ICD loader (/usr/lib/libvulkan.1.dylib) auto-selection
#     ($EDEN_VK_ICD -> Venus -> Lavapipe -> SwiftShader) + override verification
#   - Vulkan SPIR-V compute + graphics triangle render & offscreen readback golden CRC parity
#   - Cross-process IOSurface <-> VkImage & OpenGL (CGLTexImageIOSurface2D) roundtrip CRC parity
#   - 100 create/destroy blob/context/surface stress cycles with 0 panics & 0 leaked handles
#
# Usage:
#   sh tools/tests/HB-P8-virtio-gpu-3d-gate.sh [--arch arm64|amd64|both]
set -eu

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
HOST_SDK=${HOST_SDK:-$(xcrun --show-sdk-path)}
X86_ALLOW="/Users/ariya/eden-os/fleet/x86-boot-allowed"
OUT="${GATE_OUT:-/tmp/hb-p8-gpu2-gate}"
mkdir -p "$OUT" "$COORD"

ARCH_MODE="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        -h|--help) echo "Usage: $0 [--arch arm64|amd64|both]"; exit 0 ;;
        *) echo "HB-P8-GPU2 FAIL: unknown argument '$1'" >&2; exit 2 ;;
    esac
done

case "$ARCH_MODE" in
    arm64)        ARCHES="arm64" ;;
    amd64|x86_64) ARCHES="amd64" ;;
    both)         ARCHES="arm64 amd64" ;;
    *)            echo "HB-P8-GPU2 FAIL: invalid --arch '$ARCH_MODE'" >&2; exit 2 ;;
esac

BL=0; SLOT=""; CREATED_X86_ALLOW=0
cleanup() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
    [ "$CREATED_X86_ALLOW" = 0 ] || { rm -f "$X86_ALLOW"; CREATED_X86_ALLOW=0; }
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    _dl=$(( $(date +%s) + 600 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$COORD/buildlock/owner" 2>/dev/null || true)
        if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
            rm -rf "$COORD/buildlock"; continue
        fi
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P8-GPU2 FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P8-gpu2 %s %s\n' "$$" "$(date)" > "$COORD/buildlock/owner"
}

release_buildlock() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
}

acquire_bootslot() {
    _dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P8-GPU2 FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P8-gpu2 %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    echo "HB-P8-gpu2: took bootslot.$SLOT"
}

release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

echo "=== HB-P8-gpu2: 0/4 probing host QEMU virtio-gpu-gl-pci / Venus capability ==="
case "$ARCHES" in
    *arm64*) eden_qemu_select arm64 ;;
    *)       eden_qemu_select amd64 ;;
esac
QEMU_VER=$("$EDEN_QEMU_BIN" --version | head -n 1 || echo "unknown")
HOST_VENUS_CAP=0
if "$EDEN_QEMU_BIN" -M virt -device virtio-gpu-gl-pci,help >/dev/null 2>&1; then
    if "$EDEN_QEMU_BIN" -M virt -device virtio-gpu-gl-pci,help 2>&1 | grep -q "venus="; then
        HOST_VENUS_CAP=1
    fi
fi
echo "  host_qemu=\"$QEMU_VER\" virtio_gpu_gl_pci_venus=$HOST_VENUS_CAP"

echo "=== HB-P8-gpu2: 1/4 verifying staged binary hygiene (lipo / otool -D / otool -L) ==="
for _a in $ARCHES; do
    _sr="$BUILD/sysroot-$_a"
    _want_arch="arm64"; [ "$_a" = "amd64" ] && _want_arch="x86_64"
    for _rel in \
        usr/lib/libvulkan.1.dylib \
        usr/lib/libvulkan_virtio.dylib \
        usr/lib/libvk_swiftshader.dylib \
        System/Library/Frameworks/OpenGL.framework/Versions/A/OpenGL \
        System/Library/Frameworks/OpenGL.framework/Versions/A/Libraries/libGL.dylib \
        System/Library/Frameworks/OpenGL.framework/Versions/A/Libraries/libEGL.1.dylib \
        System/Library/Frameworks/OpenGL.framework/Versions/A/Libraries/libgallium-24.3.4.dylib \
        System/Library/Frameworks/OpenGL.framework/Versions/A/Libraries/libglapi.0.dylib; do
        _bin="$_sr/$_rel"
        [ -f "$_bin" ] || { echo "FAIL: missing $_bin" >&2; exit 1; }
        _got=$(lipo -archs "$_bin" 2>/dev/null || true)
        [ "$_got" = "$_want_arch" ] || { echo "FAIL: $_bin arch=$_got want=$_want_arch" >&2; exit 1; }
        _id=$(otool -D "$_bin" | tail -n 1)
        case "$_id" in
            */opt/homebrew/*|*/usr/local/*|*/Users/*)
                echo "FAIL: bad install_name $_id in $_bin" >&2; exit 1 ;;
        esac
        if otool -L "$_bin" | tail -n +2 | grep -qE '/opt/homebrew|/usr/local|/Users/'; then
            echo "FAIL: forbidden host link in $_bin" >&2; exit 1
        fi
    done
    echo "  [$_a] binary hygiene OK (arch=$_want_arch, 8/8 staged dylibs/frameworks, 0 host leaks)"
done

echo "=== HB-P8-gpu2: 2/4 compiling HB-P8-virtio-gpu-3d-probe.c ==="
for _a in $ARCHES; do
    _carch="arm64"; _min="11.0"
    if [ "$_a" = "amd64" ]; then
        _carch="x86_64"; _min="10.15"
    fi
    _sys="$BUILD/sysroot-$_a"
    /usr/bin/clang \
        -arch "$_carch" -mmacosx-version-min="$_min" \
        -isysroot "$HOST_SDK" \
        -I"$_sys/usr/include" \
        -I"$ROOT/Frameworks/OpenGL/include" \
        -O2 -Wall -Wno-deprecated-declarations \
        -c "$ROOT/tools/tests/HB-P8-virtio-gpu-3d-probe.c" \
        -o "$OUT/hb-p8-gpu2-probe-$_carch.o"
    /usr/bin/clang \
        -arch "$_carch" -mmacosx-version-min="$_min" \
        -Wl,-syslibroot,"$_sys" \
        -F"$_sys/System/Library/Frameworks" \
        -L"$_sys/usr/lib" -L"$_sys/usr/lib/system" \
        "$OUT/hb-p8-gpu2-probe-$_carch.o" \
        -lvulkan -framework OpenGL -framework IOSurface -framework IOKit -framework CoreFoundation -lSystem \
        -o "$OUT/hb-p8-gpu2-probe-$_carch"
    codesign --force --sign - "$OUT/hb-p8-gpu2-probe-$_carch" 2>/dev/null || true
    echo "  [$_a] probe compiled: $OUT/hb-p8-gpu2-probe-$_carch"
done

run_boot_case() {
    _arch="$1"
    _case_name="$2"
    _gpu_dev="$3"
    _img="$4"
    _out="$OUT/${_arch}-${_case_name}"
    mkdir -p "$_out"

    acquire_bootslot
    if [ "$_arch" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
        mkdir -p "$(dirname "$X86_ALLOW")"
        printf 'HB-P8-gpu2 %s\n' "$$" > "$X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    _esp="${_img%.img}.esp.img"
    _hfs="${_img%.img}.hfs.img"

    if [ "$_arch" = "arm64" ]; then
        _timeout="${P8_GPU2_TIMEOUT_ARM64:-180}"
        eden_qemu_select arm64 --firmware
        set -- "$EDEN_QEMU_BIN" \
            -M virt,gic-version=3,highmem=on -accel hvf -cpu host -smp 2 -m 2G \
            -bios "$EDEN_QEMU_FW" \
            -device "$_gpu_dev" \
            -drive "if=none,id=esp,format=raw,file=$_esp" \
            -device virtio-blk-device,drive=esp \
            -device ahci,id=ahci0 \
            -drive "if=none,id=root,format=raw,file=$_hfs" \
            -device ide-hd,drive=root,bus=ahci0.0 \
            -display none -monitor none -no-reboot -serial stdio
    else
        _timeout="${P8_GPU2_TIMEOUT_AMD64:-360}"
        eden_qemu_select amd64 --firmware
        set -- "$EDEN_QEMU_BIN" \
            -M q35 -cpu Penryn -m 2G -accel tcg \
            -vga none -device "$_gpu_dev" \
            -drive "file=$_esp,format=raw,file.locking=off" \
            -drive "file=$_hfs,format=raw,file.locking=off" \
            -drive "if=pflash,format=raw,readonly=on,file=$EDEN_QEMU_FW" \
            -snapshot -display none -monitor none -no-reboot -no-shutdown -serial stdio
    fi

    echo "=== HB-P8-gpu2: booting [$_arch/$_case_name] (-device $_gpu_dev) ==="
    /usr/bin/python3 -u - "$_arch" "$_case_name" "$_out" "$_timeout" "$@" << 'PY'
import os, re, select, subprocess, sys, time

arch, case_name, out, timeout_s = sys.argv[1], sys.argv[2], sys.argv[3], float(sys.argv[4])
cmd = sys.argv[5:]

ser_path = os.path.join(out, "serial.log")
err_path = os.path.join(out, "qemu.err")
crc_path = os.path.join(out, "crcs.txt")
ser_f = open(ser_path, "wb")
err_f = open(err_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=err_f, bufsize=0)
fd = proc.stdout.fileno()
buf = bytearray()
deadline = time.monotonic() + timeout_s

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
            time.sleep(1.0); pump(0.1)
            raise SystemExit(f"FAIL [{arch}/{case_name}]: kernel panic detected")
        if proc.poll() is not None:
            raise SystemExit(f"FAIL [{arch}/{case_name}]: QEMU exited early rc={proc.returncode}")
    raise SystemExit(f"FAIL [{arch}/{case_name}]: timed out waiting for {pat!r}")

def send_paced(s):
    for ch in s.encode():
        proc.stdin.write(bytes([ch]))
        proc.stdin.flush()
        time.sleep(0.015)

try:
    pos = wait_for(rb"login:")
    time.sleep(0.4)
    send_paced("root\n")
    t_end = min(deadline, time.monotonic() + 45.0)
    while time.monotonic() < t_end:
        pump(0.1)
        tail = bytes(buf[pos:])
        if b"Password:" in tail:
            send_paced("\n"); pos = len(buf)
        if re.search(rb"(# |\$ |root@)", tail):
            break
    time.sleep(0.3)

    # 1. Main P8-GPU-2 probe (auto-selected ICD + compute + triangle + xproc IOSurface VK/GL + 100-cycle stress)
    cmd_pos = len(buf)
    send_paced("/usr/local/bin/hb-p8-virtio-gpu-3d-probe\n")
    wait_for(rb"HB_P8_VIRTIO_GPU_3D_PROBE_DONE fails=\d+", cmd_pos)

    # 2. Explicit EDEN_VK_ICD override: Venus ICD load & graceful handling
    v_pos = len(buf)
    send_paced("EDEN_VK_ICD=/usr/lib/libvulkan_virtio.dylib /usr/local/bin/hb-p8-virtio-gpu-3d-probe --icd-override-check\n")
    wait_for(rb"ICD_OVERRIDE_RESULT env=/usr/lib/libvulkan_virtio\.dylib", v_pos)

    # 3. Explicit EDEN_VK_ICD override: SwiftShader ICD
    s_pos = len(buf)
    send_paced("EDEN_VK_ICD=/usr/lib/libvk_swiftshader.dylib /usr/local/bin/hb-p8-virtio-gpu-3d-probe --icd-override-check\n")
    wait_for(rb"ICD_OVERRIDE_RESULT env=/usr/lib/libvk_swiftshader\.dylib", s_pos)

    # 4. Check ReportCrash corpses
    rc_pos = len(buf)
    send_paced("RC_CNT=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | wc -l | tr -d ' '); echo RC_CORPSES=$RC_CNT\n")
    wait_for(rb"RC_CORPSES=\d+", rc_pos)
    time.sleep(0.3); pump(0.1)

    probe_text = bytes(buf[cmd_pos:]).decode("utf-8", "replace").replace("\r", "")
    for line in probe_text.splitlines():
        if line.startswith(("PROBE_PASS ", "PROBE_FAIL ", "HB_P8_VIRTIO_GPU_3D_PROBE_DONE", "ICD_OVERRIDE_RESULT ", "RC_CORPSES=")):
            print(f"  [{arch}/{case_name}] {line}", flush=True)

    m_rc = re.search(r"RC_CORPSES=(\d+)", probe_text)
    corpses = int(m_rc.group(1)) if m_rc else 0
    if corpses != 0:
        raise SystemExit(f"FAIL [{arch}/{case_name}]: ReportCrash corpses={corpses}")

    if "HB_P8_VIRTIO_GPU_3D_PROBE_DONE fails=0" not in probe_text:
        raise SystemExit(f"FAIL [{arch}/{case_name}]: probe reported non-zero fails")

    for req_tag in ("VK_ICD_ENUM", "VK_COMPUTE", "VK_TRIANGLE_RENDER",
                    "XPROC_IOSURFACE_VK", "XPROC_IOSURFACE_GL", "STRESS_100_CYCLES"):
        if f"PROBE_PASS {req_tag} " not in probe_text:
            raise SystemExit(f"FAIL [{arch}/{case_name}]: missing PROBE_PASS {req_tag}")

    # Verify SwiftShader override enumerated >= 1 device
    if not re.search(r"ICD_OVERRIDE_RESULT env=/usr/lib/libvk_swiftshader\.dylib selected=swiftshader .*vk_res=0 pdevs=[1-9]", probe_text):
        raise SystemExit(f"FAIL [{arch}/{case_name}]: SwiftShader EDEN_VK_ICD override failed")

    # Verify Venus override loaded cleanly (selected=venus, 0 crash)
    if not re.search(r"ICD_OVERRIDE_RESULT env=/usr/lib/libvulkan_virtio\.dylib selected=venus path=/usr/lib/libvulkan_virtio\.dylib icd_ver=5", probe_text):
        raise SystemExit(f"FAIL [{arch}/{case_name}]: Venus EDEN_VK_ICD override did not load cleanly")

    # Save golden CRCs for cross-arch comparison
    m_comp = re.search(r"PROBE_PASS VK_COMPUTE crc=(0x[0-9a-fA-F]+)", probe_text)
    m_tri  = re.search(r"PROBE_PASS VK_TRIANGLE_RENDER crc=(0x[0-9a-fA-F]+)", probe_text)
    with open(crc_path, "w") as cf:
        cf.write(f"comp={m_comp.group(1) if m_comp else 'none'}\n")
        cf.write(f"tri={m_tri.group(1) if m_tri else 'none'}\n")

finally:
    if proc.poll() is None:
        proc.terminate()
        try: proc.wait(timeout=5)
        except subprocess.TimeoutExpired: proc.kill(); proc.wait()
    ser_f.close(); err_f.close()
PY
    _rc=$?
    release_bootslot
    if [ "$_arch" = "amd64" ] && [ "$CREATED_X86_ALLOW" = 1 ]; then
        rm -f "$X86_ALLOW"
        CREATED_X86_ALLOW=0
    fi
    return "$_rc"
}

TOTAL_FAILS=0
for _a in $ARCHES; do
    _carch="arm64"; [ "$_a" = "amd64" ] && _carch="x86_64"
    _sysroot="$BUILD/sysroot-$_a"
    _img="$OUT/p8-gpu2-$_a.img"

    echo "=== HB-P8-gpu2: 3/4 [$_a] staging probe & disk image ==="
    acquire_buildlock
    mkdir -p "$_sysroot/usr/local/bin"
    cp -f "$OUT/hb-p8-gpu2-probe-$_carch" "$_sysroot/usr/local/bin/hb-p8-virtio-gpu-3d-probe"
    chmod 755 "$_sysroot/usr/local/bin/hb-p8-virtio-gpu-3d-probe"

    sh "$ROOT/tools/mkimage.sh" \
        --arch "$_carch" --format real --hfs-free-mb 128 --root "$_sysroot" \
        --boot-args "serial=3" -o "$_img" > "$OUT/mkimage-$_a.log" 2>&1 || {
        echo "FAIL: [$_a] mkimage failed (see $OUT/mkimage-$_a.log)" >&2
        tail -n 30 "$OUT/mkimage-$_a.log" >&2
        exit 1
    }
    release_buildlock

    echo "=== HB-P8-gpu2: 4/4 [$_a] running cold-boot QEMU verification ==="
    if [ "$_a" = "arm64" ]; then
        if [ "$HOST_VENUS_CAP" -eq 1 ]; then
            if ! run_boot_case "arm64" "venus" "virtio-gpu-gl-pci,blob=true,venus=true" "$_img"; then
                TOTAL_FAILS=$((TOTAL_FAILS + 1))
            fi
        fi
        if ! run_boot_case "arm64" "2d" "virtio-gpu-pci" "$_img"; then
            TOTAL_FAILS=$((TOTAL_FAILS + 1))
        fi
    else
        if ! run_boot_case "amd64" "2d" "virtio-gpu-pci" "$_img"; then
            TOTAL_FAILS=$((TOTAL_FAILS + 1))
        fi
    fi
done

# Cross-arch golden CRC parity check when running both arches
if [ "$ARCH_MODE" = "both" ] && [ -f "$OUT/arm64-2d/crcs.txt" ] && [ -f "$OUT/amd64-2d/crcs.txt" ]; then
    ARM_COMP=$(grep '^comp=' "$OUT/arm64-2d/crcs.txt" | cut -d= -f2)
    AMD_COMP=$(grep '^comp=' "$OUT/amd64-2d/crcs.txt" | cut -d= -f2)
    ARM_TRI=$(grep '^tri=' "$OUT/arm64-2d/crcs.txt" | cut -d= -f2)
    AMD_TRI=$(grep '^tri=' "$OUT/amd64-2d/crcs.txt" | cut -d= -f2)
    if [ "$ARM_COMP" != "$AMD_COMP" ] || [ "$ARM_COMP" = "none" ]; then
        echo "FAIL: cross-arch VK_COMPUTE CRC mismatch (arm64=$ARM_COMP amd64=$AMD_COMP)" >&2
        TOTAL_FAILS=$((TOTAL_FAILS + 1))
    else
        echo "  PASS  Cross-arch arm64 vs amd64 VK_COMPUTE golden CRC parity ($ARM_COMP)"
    fi
    if [ "$ARM_TRI" != "$AMD_TRI" ] || [ "$ARM_TRI" = "none" ]; then
        echo "FAIL: cross-arch VK_TRIANGLE_RENDER CRC mismatch (arm64=$ARM_TRI amd64=$AMD_TRI)" >&2
        TOTAL_FAILS=$((TOTAL_FAILS + 1))
    else
        echo "  PASS  Cross-arch arm64 vs amd64 VK_TRIANGLE_RENDER golden CRC parity ($ARM_TRI)"
    fi
fi

if [ "$TOTAL_FAILS" -ne 0 ]; then
    echo "HB-P8-VIRTIO-GPU-3D-GATE ($ARCH_MODE): FAILED (FAILS=$TOTAL_FAILS)" >&2
    exit 1
fi
echo "HB-P8-VIRTIO-GPU-3D-GATE ($ARCH_MODE): ALL PASS (FAILS=0)"
