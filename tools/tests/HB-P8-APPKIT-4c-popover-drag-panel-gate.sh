#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-APPKIT-4c-popover-drag-panel-gate.sh -- Host-first dual-arch
# (arm64 HVF + amd64 TCG) parity & hygiene gate for P8-APPKIT-4c:
#   - Arrowed & detachable NSPopover (flipping, Harmony tokens, transient close,
#     detach delegate lifecycle)
#   - NSDraggingSession + NSFilePromiseProvider/Receiver async delivery to /tmp
#   - Modern NSOpenPanel / NSSavePanel allowedContentTypes (UTType),
#     accessoryViewDisclosed & showsTagField (zero TCC/sandbox prompts)
#   - Host macOS vs EdenOS (arm64 + amd64) diff-oracle.sh parity
#
# Usage:
#   sh tools/tests/HB-P8-APPKIT-4c-popover-drag-panel-gate.sh [--arch arm64|amd64|both] [--host-only]
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "P8-APPKIT-4c-popover-drag-panel" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/appkit/p8_appkit_4c_popover_drag_panel_test.m"
HOST_OUT="$GATE_OUT/host-ref.txt"
CCACHE_BIN=$(command -v ccache 2>/dev/null || true)
mkdir -p "$GATE_OUT" "$GATE_BUILD/ccache"

BOOTSLOT=""

acquire_bootslot() {
    while true; do
        for _s in "$GATE_COORD/bootslot.1" "$GATE_COORD/bootslot.2"; do
            if mkdir "$_s" 2>/dev/null; then
                BOOTSLOT="$_s"
                printf '%s %s %s\n' "$GATE_ID" "$$" "$(date)" > "$BOOTSLOT/owner"
                return 0
            fi
            _o=$(awk '{print $2; exit}' "$_s/owner" 2>/dev/null || true)
            if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
                rm -rf "$_s"
            fi
        done
        sleep 2
    done
}

release_bootslot() {
    if [ -n "$BOOTSLOT" ]; then
        rm -rf "$BOOTSLOT"
        BOOTSLOT=""
    fi
}

find_edk2() {
    _qbin="$1"
    _fname="$2"
    _qdir=$(dirname -- "$_qbin")
    for _cand in \
        "$_qdir/../share/qemu/$_fname" \
        "/usr/local/share/qemu/$_fname" \
        "/usr/share/qemu/$_fname" \
        "/usr/share/edk2/aarch64/$_fname" \
        "/usr/share/edk2/ovmf/$_fname"; do
        if [ -r "$_cand" ]; then
            echo "$_cand"
            return 0
        fi
    done
    return 1
}

gate_info "[host] Compiling & running macOS reference oracle"
(
    export P8_4C_SKIP_XPC=1
    gate_diff_host "$PROBE_SRC" "$HOST_OUT" -O2 -Wall -Wno-deprecated-declarations \
        -framework AppKit -framework Foundation -framework UniformTypeIdentifiers
)
if ! grep -q "PROBE_DONE FAILS=0" "$HOST_OUT"; then
    cat "$HOST_OUT" >&2
    gate_die "[host] reference oracle failed"
fi
_host_checks=$(grep -c '^CHECK ' "$HOST_OUT" || true)
echo "OK [host] reference oracle PASS: $_host_checks CHECK lines"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    echo "HB-P8-APPKIT-4c-POPOVER-DRAG-PANEL-GATE-HOST-PASS"
    exit 0
fi

build_and_audit_arch() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"
        _tr="aarch64-apple-darwin"
        _sys="$GATE_BUILD/sysroot-arm64"
        _obj="$GATE_BUILD/out/arm64-obj"
        _sdk="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        _ep=""
        _extra_cflags="-Wno-incompatible-sysroot"
    else
        _ta="x86_64"
        _tr="x86_64-apple-darwin"
        _sys="$GATE_BUILD/sysroot-amd64"
        _obj="$GATE_BUILD/out/amd64-obj"
        _sdk="$GATE_ROOT/out/amd64-sdk"
        _ep="$GATE_ROOT/out/amd64-bringup/bin"
        _extra_cflags="-march=penryn -mno-sse4.2 -mno-popcnt -mno-avx -mno-avx2 -mno-fma -mno-f16c -mno-avx512f -mno-bmi2 -Wno-incompatible-sysroot"
    fi

    if [ "${SKIP_BUILD:-0}" != "1" ]; then
        _wd="$_obj/tools"
        mkdir -p "$_wd"
        for _tool in clang clang++; do
            if [ -n "$CCACHE_BIN" ]; then
                printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexport CCACHE_DIR="%s/ccache"\nexec "%s" "%s/usr/bin/%s" --target=%s "$@"\n' \
                    "$GATE_BUILD" "$CCACHE_BIN" "$GATE_TC" "$_tool" "$_tr" > "$_wd/$_tool-$_arch"
            else
                printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/%s" --target=%s "$@"\n' \
                    "$GATE_TC" "$_tool" "$_tr" > "$_wd/$_tool-$_arch"
            fi
            chmod +x "$_wd/$_tool-$_arch"
        done

        gate_info "[$_arch] Building Frameworks/AppKit"
        (
            [ -n "$_ep" ] && [ -d "$_ep" ] && export PATH="$_ep:$PATH"
            export CC="$_wd/clang-$_arch" CXX="$_wd/clang++-$_arch"
            export MAKEOBJDIRPREFIX="$_obj" MAKESYSPATH="$GATE_ROOT/BSD/share/mk"
            export SYSROOT_DIR="$_sys" EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" TARGET_ARCH="$_ta"
            export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ CFLAGS="-Wno-incompatible-sysroot"
            unset MACOSX_DEPLOYMENT_TARGET
            if [ "$_arch" = "arm64" ]; then
                VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR EDEN_SDKROOT_MACOSX RAVYN_SDKROOT_MACOSX TARGET_TRIPLE TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"
                set --
                export SUBDIR=""
                for v in $VARS; do
                    val=$(cd "$GATE_ROOT" && env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
                    [ -n "$val" ] && set -- "$@" "$v=$val"
                done
                unset SUBDIR
                set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR="$_sys" EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" MAKEOBJDIRPREFIX="$_obj" HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
                bmake -C "$GATE_ROOT/Frameworks/AppKit" "$@" -j4 all > "$GATE_OUT/build-$_arch.log" 2>&1
            else
                bmake -C "$GATE_ROOT" TARGET_ARCH=x86_64 EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" SYSROOT_DIR="$_sys" \
                    MAKEOBJDIRPREFIX="$_obj" SKIP_STAGE_DEPS=1 CC="$_wd/clang-$_arch" CXX="$_wd/clang++-$_arch" \
                    -j4 TOP_SUBDIR="Frameworks/AppKit" all > "$GATE_OUT/build-$_arch.log" 2>&1
            fi
        ) || {
            tail -n 60 "$GATE_OUT/build-$_arch.log" >&2
            gate_die "[$_arch] AppKit build failed"
        }
    fi

    gate_info "[$_arch] Binary hygiene audit (AppKit)"
    _ak="$_sys/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
    [ -f "$_ak" ] || _ak="$_sys/System/Library/Frameworks/AppKit.framework/Versions/A/AppKit"
    gate_verify_bin "$_arch" "$_ak"

    gate_info "[$_arch] Cross-compiling EdenOS popover/drag/panel parity probe"
    mkdir -p "$_sys/usr/local/bin"
    _probe_bin="$_sys/usr/local/bin/p8_appkit_4c_popover_drag_panel_test"
    "$GATE_TC/usr/bin/clang" -arch "$_ta" --target="$_tr" -O2 -Wall -fblocks \
        -Wno-deprecated-declarations -Wno-missing-method-return-type -Wno-ignored-pragmas -Wno-nullability-completeness \
        $_extra_cflags \
        --sysroot="$_sdk" -mmacos-version-min=11.0 \
        --ld-path="$GATE_TC/usr/bin/ld64" \
        -I"$GATE_ROOT" -I"$GATE_ROOT/Frameworks" -I"$GATE_ROOT/PrivateFrameworks" \
        -isystem "$_sys/usr/include" \
        -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
        -F"$_sys/System/Library/Frameworks" \
        -F"$_sys/System/Library/PrivateFrameworks" \
        "$PROBE_SRC" -framework AppKit -framework Foundation -framework CoreFoundation \
        -framework UniformTypeIdentifiers -lobjc -lSystem \
        -o "$_probe_bin"
    chmod 755 "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"
    echo "OK [$_arch] probe compiled & hygiene PASS"
}

stage_guest_cmds() {
    _root="$1"
    cat > "$_root/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P8-APPKIT-4c-GUEST: Running p8_appkit_4c_popover_drag_panel_test ==="
/usr/local/bin/p8_appkit_4c_popover_drag_panel_test
RC=$?
echo "P8-APPKIT-4c-GUEST probe_rc=$RC"
[ "$RC" -eq 0 ] || FAILS=$((FAILS + 1))

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-APPKIT-4c-GUEST CORPSES=$CORPSES"
[ "$CORPSES" = "0" ] || FAILS=$((FAILS + 1))

echo "P8-APPKIT-4c-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-APPKIT-4c-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_root/usr/local/share/gate-cmds.sh"
}

run_gate() {
    _arch="$1"
    _out="$GATE_OUT/$_arch"
    mkdir -p "$_out"

    if [ "$_arch" = "arm64" ]; then
        _sys="$GATE_BUILD/sysroot-arm64"
        _mka="arm64"
        _qbin=$(command -v qemu-system-aarch64 2>/dev/null || true)
        [ -n "$_qbin" ] || gate_die "qemu-system-aarch64 not found in PATH"
        _edk2=$(find_edk2 "$_qbin" "edk2-aarch64-code.fd") || gate_die "edk2-aarch64-code.fd not found"
    else
        _sys="$GATE_BUILD/sysroot-amd64"
        _mka="x86_64"
        _qbin=$(command -v qemu-system-x86_64 2>/dev/null || true)
        [ -n "$_qbin" ] || gate_die "qemu-system-x86_64 not found in PATH"
        _edk2=$(find_edk2 "$_qbin" "edk2-x86_64-code.fd") || gate_die "edk2-x86_64-code.fd not found"
    fi

    cleanup_gate() {
        [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
        rm -f "$_out/qemu.pid" "$_out/gate.img" "$_out/gate.esp.img" "$_out/gate.hfs.img"
        release_bootslot
    }
    trap cleanup_gate INT TERM EXIT
    [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
    rm -f "$_out/qemu.pid" "$_out/serial.log" "$_out/qemu.log"

    gate_acquire_lock
    _stage="$_out/stage-root"
    rm -rf "$_stage"
    cp -cR "$_sys" "$_stage"
    rm -rf "$_stage/System/Library/dyld/dyld_shared_cache_"* \
           "$_stage/var/db/dyld/dyld_shared_cache_"*
    stage_guest_cmds "$_stage"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 384 \
        --root "$_stage" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
    rm -rf "$_stage"
    gate_release_lock

    acquire_bootslot
    gate_info "[$_arch] Cold-booting QEMU (slot=$BOOTSLOT)"
    python3 - "$_arch" "$_out" "$_qbin" "$_edk2" << 'PYEOF'
import os, select, subprocess, sys, time

arch, out, qbin, edk2 = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")

if arch == "arm64":
    argv = [
        qbin, "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", edk2,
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
        "-drive", f"if=pflash,format=raw,readonly=on,file={edk2}",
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
timeout_s = 240 if arch == "arm64" else 720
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
            if "GATE-OK" in txt or "FAIL: P8-APPKIT-4c-GUEST" in txt or "panic(" in txt:
                break
finally:
    try:
        p.terminate(); p.wait(timeout=5)
    except Exception:
        try:
            p.kill(); p.wait(timeout=5)
        except Exception:
            pass
    ser.close()
PYEOF

    release_bootslot

    gate_assert_serial_clean "$_out/serial.log"
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        tail -n 80 "$_out/serial.log" >&2
        cleanup_gate
        gate_die "[$_arch] missing GATE-OK in $_out/serial.log"
    fi

    gate_info "[$_arch] Host-vs-Guest diff-oracle.sh parity audit"
    tr -d '\r' < "$_out/serial.log" > "$_out/guest-clean.txt"
    gate_diff_compare "$HOST_OUT" "$_out/guest-clean.txt" "P8-APPKIT-4c-$_arch"

    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P8-APPKIT-4c-POPOVER-DRAG-PANEL-GATE PASS ==="
}

gate_acquire_lock
for _a in $GATE_ARCHES; do
    build_and_audit_arch "$_a"
done
gate_release_lock

for _a in $GATE_ARCHES; do
    run_gate "$_a"
done
echo "HB-P8-APPKIT-4c-POPOVER-DRAG-PANEL-GATE-ALL-PASS"
