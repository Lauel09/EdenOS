#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# HB-APPKIT-2-geometry-gate.sh -- APP-SHARED-APPKIT-1 host + arm64 HVF
# gate for ported per-class AppKit geometry tests (NSAffineTransform, NSBezierPath).
#
# Builds Frameworks/AppKit from the working tree with the toolchain compiler into a
# private sysroot/SDK copy, boots an image made from that copy, and checks in the
# guest that the image's AppKit is the binary that was built.  The shared sysroot is
# never modified.
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "APPKIT-2-geometry" "$@"

ROOT="$GATE_ROOT"
BUILD="$GATE_BUILD"
TC="$GATE_TC"
OUT_BASE="$GATE_OUT"
mkdir -p "$OUT_BASE"
WORK_DIR=$(mktemp -d "${OUT_BASE:?}/private.XXXXXX")

run_host_tests() {
    _cc=$(command -v clang)
    echo "=== [host] AppKit geometry oracles ==="
    "$_cc" -fobjc-arc -Wall -Wextra -framework Foundation -framework AppKit \
        "$ROOT/tools/tests/apitests/appkit/appkit_nsaffinetransform_test.m" -o "$OUT_BASE/affine-host"
    "$OUT_BASE/affine-host" > "$OUT_BASE/affine-host.log"
    grep -q "SUMMARY appkit_nsaffinetransform_test fails=0" "$OUT_BASE/affine-host.log"
    "$_cc" -fobjc-arc -Wall -Wextra -framework Foundation -framework AppKit \
        "$ROOT/tools/tests/apitests/appkit/appkit_nsbezierpath_test.m" -o "$OUT_BASE/bezier-host"
    "$OUT_BASE/bezier-host" > "$OUT_BASE/bezier-host.log"
    grep -q "SUMMARY appkit_nsbezierpath_test fails=0" "$OUT_BASE/bezier-host.log"
    python3 "$ROOT/tools/tests/apitests/appkit/scene_diff.py" --help >/dev/null 2>&1 || true
    printf 'SCENE demo\n11223344ffeeddcc\nPATH 0 0 10 10\nDISP 1\n' > "$OUT_BASE/scene-a.txt"
    cp "$OUT_BASE/scene-a.txt" "$OUT_BASE/scene-b.txt"
    printf 'SCENE demo\n11223345ffeeddcc\nPATH 0 0 10 10\nDISP 1\n' > "$OUT_BASE/scene-c.txt"
    python3 "$ROOT/tools/tests/apitests/appkit/scene_diff.py" "$OUT_BASE/scene-a.txt" "$OUT_BASE/scene-b.txt" > "$OUT_BASE/scene-same.log"
    if python3 "$ROOT/tools/tests/apitests/appkit/scene_diff.py" "$OUT_BASE/scene-a.txt" "$OUT_BASE/scene-c.txt" > "$OUT_BASE/scene-diff.log"; then
        echo "FAIL: scene_diff accepted differing dumps" >&2
        return 1
    fi
    grep -q "scenes identical: 1 of 1" "$OUT_BASE/scene-same.log"
    echo "CHECK host-appkit-2-geometry: PASS"
}

build_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"
        _tr="aarch64-apple-darwin"
        _mka="arm64"
        _extra_cflags=""
        _base_sys="$BUILD/sysroot-arm64"
        _base_sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        [ -d "$_base_sdk" ] || _base_sdk="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
    else
        _ta="x86_64"
        _tr="x86_64-apple-darwin"
        _extra_cflags="-march=penryn -mno-sse4.2 -mno-popcnt -mno-avx -mno-avx2 -mno-fma -mno-f16c -mno-avx512f -mno-bmi2 -Wno-incompatible-sysroot"
        _base_sys="$BUILD/sysroot-amd64"
        _base_sdk="$ROOT/out/amd64-sdk"
        [ -d "$_base_sdk" ] || _base_sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-amd64.sdk"
    fi
    if [ "$_arch" = "arm64" ]; then
        _mka="arm64"
    else
        _mka="x86_64"
    fi
    [ -d "$_base_sys" ] || gate_die "[$_arch] missing base sysroot: $_base_sys"
    [ -d "$_base_sdk" ] || gate_die "[$_arch] missing base SDK: $_base_sdk"
    _out="$OUT_BASE/$_arch"
    mkdir -p "$_out"
    _work="$WORK_DIR/$_arch"
    _sys="$_work/sysroot"
    _sdk="$_work/sdk"
    _obj="$_work/obj"
    mkdir -p "$_work/tools"

    echo "=== [$_arch] Cloning shared sysroot and SDK into private copies ==="
    cp -cR "$_base_sys" "$_sys" 2>/dev/null || cp -R "$_base_sys" "$_sys"
    cp -cR "$_base_sdk" "$_sdk" 2>/dev/null || cp -R "$_base_sdk" "$_sdk"

    _ccache=$(command -v ccache 2>/dev/null || true)
    for _tool in clang clang++; do
        if [ -n "$_ccache" ]; then
            printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexport CCACHE_DIR="%s/ccache"\nexec "%s" "%s/usr/bin/%s" --target=%s "$@"\n' \
                "$BUILD" "$_ccache" "$TC" "$_tool" "$_tr" > "$_work/tools/$_tool-$_arch"
        else
            printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/%s" --target=%s "$@"\n' \
                "$TC" "$_tool" "$_tr" > "$_work/tools/$_tool-$_arch"
        fi
        chmod +x "$_work/tools/$_tool-$_arch"
    done

    echo "=== [$_arch] Building Frameworks/AppKit from the working tree into private sysroot ==="
    if ! (
        if [ "$_arch" = "amd64" ] && [ -d "$ROOT/out/amd64-bringup/bin" ]; then
            export PATH="$ROOT/out/amd64-bringup/bin:$PATH"
        fi
        export CC="$_work/tools/clang-$_arch" CXX="$_work/tools/clang++-$_arch"
        export MAKEOBJDIRPREFIX="$_obj" MAKESYSPATH="$ROOT/BSD/share/mk"
        export SYSROOT_DIR="$_sys" EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" TARGET_ARCH="$_ta"
        export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ CFLAGS="-Wno-incompatible-sysroot"
        unset MACOSX_DEPLOYMENT_TARGET
        if [ "$_arch" = "arm64" ]; then
            VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR EDEN_SDKROOT_MACOSX RAVYN_SDKROOT_MACOSX TARGET_TRIPLE TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"
            set --
            export SUBDIR=""
            for v in $VARS; do
                val=$(cd "$ROOT" && env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
                [ -z "$val" ] || set -- "$@" "$v=$val"
            done
            unset SUBDIR
            set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR="$_sys" EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" \
                MAKEOBJDIRPREFIX="$_obj" HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
            bmake -C "$ROOT/Frameworks/AppKit" "$@" -j4 all
        else
            bmake -C "$ROOT" TARGET_ARCH=x86_64 EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" SYSROOT_DIR="$_sys" \
                MAKEOBJDIRPREFIX="$_obj" SKIP_STAGE_DEPS=1 CC="$_work/tools/clang-$_arch" \
                CXX="$_work/tools/clang++-$_arch" -j4 TOP_SUBDIR="Frameworks/AppKit" all
        fi
    ) > "$_out/build-$_arch.log" 2>&1; then
        tail -n 60 "$_out/build-$_arch.log" >&2
        rm -rf "$_work"
        gate_die "[$_arch] AppKit build failed"
    fi

    _ak="$_sys/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
    [ -f "$_ak" ] || _ak="$_sys/System/Library/Frameworks/AppKit.framework/Versions/A/AppKit"
    _sdk_ak="$_sdk/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
    [ -f "$_sdk_ak" ] || _sdk_ak="$_sdk/System/Library/Frameworks/AppKit.framework/Versions/A/AppKit"
    _obj_ak=$(find "$_obj" -type f -path '*/AppKit.framework/Versions/C/AppKit' -print 2>/dev/null | head -n 1 || true)
    if [ ! -f "$_ak" ] || [ ! -f "$_sdk_ak" ] || [ -z "$_obj_ak" ] || [ ! -f "$_obj_ak" ]; then
        rm -rf "$_work"
        gate_die "[$_arch] built AppKit missing (sysroot=$_ak sdk=$_sdk_ak obj=${_obj_ak:-none})"
    fi
    _built_sha=$(shasum -a 256 "$_ak" | awk '{print $1}')
    _sdk_sha=$(shasum -a 256 "$_sdk_ak" | awk '{print $1}')
    _obj_sha=$(shasum -a 256 "$_obj_ak" | awk '{print $1}')
    if [ "$_built_sha" != "$_sdk_sha" ] || [ "$_built_sha" != "$_obj_sha" ]; then
        rm -rf "$_work"
        gate_die "[$_arch] private sysroot AppKit does not match the working-tree build"
    fi
    printf '%s\n' "$_built_sha" > "$_out/expected-appkit.sha"
    echo "APPKIT-2-GEOMETRY-BUILD [$_arch] appkit_sha=$_built_sha"
    gate_verify_bin "$_arch" "$_ak"

    echo "=== [$_arch] Cross-compiling EdenOS geometry probes ==="
    mkdir -p "$_sys/usr/local/bin" "$_sys/usr/local/share"
    if ! "$TC/usr/bin/clang" -arch "$_ta" --target="$_tr" -O2 -Wall -Wextra -fobjc-arc \
        -Wno-deprecated-declarations -Wno-missing-method-return-type -Wno-ignored-pragmas -Wno-nullability-completeness \
        $_extra_cflags --sysroot="$_sdk" -mmacosx-version-min=10.15 \
        --ld-path="$TC/usr/bin/ld64" \
        -I"$ROOT" -I"$ROOT/Frameworks" -I"$ROOT/PrivateFrameworks" \
        -isystem "$_sys/usr/include" \
        -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
        -F"$_sys/System/Library/Frameworks" \
        -F"$_sys/System/Library/PrivateFrameworks" \
        "$ROOT/tools/tests/apitests/appkit/appkit_nsaffinetransform_test.m" \
        -framework AppKit -framework Foundation -framework CoreFoundation -lobjc -lSystem \
        -o "$_sys/usr/local/bin/HB-APPKIT-2-geometry-probe" > "$_out/build-probe-$_arch.log" 2>&1; then
        tail -n 60 "$_out/build-probe-$_arch.log" >&2
        rm -rf "$_work"
        gate_die "[$_arch] affine probe build failed"
    fi
    if ! "$TC/usr/bin/clang" -arch "$_ta" --target="$_tr" -O2 -Wall -Wextra -fobjc-arc \
        -Wno-deprecated-declarations -Wno-missing-method-return-type -Wno-ignored-pragmas -Wno-nullability-completeness \
        $_extra_cflags --sysroot="$_sdk" -mmacosx-version-min=10.15 \
        --ld-path="$TC/usr/bin/ld64" \
        -I"$ROOT" -I"$ROOT/Frameworks" -I"$ROOT/PrivateFrameworks" \
        -isystem "$_sys/usr/include" \
        -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
        -F"$_sys/System/Library/Frameworks" \
        -F"$_sys/System/Library/PrivateFrameworks" \
        "$ROOT/tools/tests/apitests/appkit/appkit_nsbezierpath_test.m" \
        -framework AppKit -framework Foundation -framework CoreFoundation -lobjc -lSystem \
        -o "$_sys/usr/local/bin/HB-APPKIT-2-bezier-probe" >> "$_out/build-probe-$_arch.log" 2>&1; then
        tail -n 60 "$_out/build-probe-$_arch.log" >&2
        rm -rf "$_work"
        gate_die "[$_arch] bezier probe build failed"
    fi
    chmod 755 "$_sys/usr/local/bin/HB-APPKIT-2-geometry-probe" "$_sys/usr/local/bin/HB-APPKIT-2-bezier-probe"
    gate_verify_bin "$_arch" "$_sys/usr/local/bin/HB-APPKIT-2-geometry-probe" "$_sys/usr/local/bin/HB-APPKIT-2-bezier-probe"
    echo "CHECK $_arch-build-verify: PASS"
}

stage_guest_cmds() {
    _sys="$1"
    _expected="$2"
    mkdir -p "$_sys/usr/local/share"
    printf '%s\n' "$_expected" > "$_sys/usr/local/share/HB-APPKIT-2-geometry.sha"
    cat > "$_sys/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== APPKIT-2-GEOMETRY-GUEST: image AppKit matches working-tree build ==="
EXPECTED=$(cat /usr/local/share/HB-APPKIT-2-geometry.sha 2>/dev/null || true)
GOT=$(shasum -a 256 /System/Library/Frameworks/AppKit.framework/Versions/C/AppKit 2>/dev/null || true)
GOT=${GOT%% *}
echo "APPKIT-2-GEOMETRY-GUEST appkit_sha=$GOT expected=$EXPECTED"
if [ -n "$EXPECTED" ] && [ -n "$GOT" ] && [ "$GOT" = "$EXPECTED" ]; then
    echo "CHECK image-appkit-matches-build: PASS"
else
    echo "CHECK image-appkit-matches-build: FAIL"
    FAILS=$((FAILS + 1))
fi

echo "=== APPKIT-2-GEOMETRY-GUEST: affine transform oracle ==="
/usr/local/bin/HB-APPKIT-2-geometry-probe > /tmp/appkit-affine.out 2>/tmp/appkit-affine.err
RC=$?
grep "^CHECK " /tmp/appkit-affine.out
grep "^SUMMARY " /tmp/appkit-affine.out
AFFINE_CHECKS=$(grep -c "^CHECK " /tmp/appkit-affine.out 2>/dev/null || true)
echo "APPKIT-2-GEOMETRY-GUEST affine rc=$RC checks=$AFFINE_CHECKS"
[ "$RC" -eq 0 ] || { cat /tmp/appkit-affine.err; FAILS=$((FAILS + 1)); }
[ "$AFFINE_CHECKS" -eq 18 ] || FAILS=$((FAILS + 1))
grep -q "SUMMARY appkit_nsaffinetransform_test fails=0" /tmp/appkit-affine.out || FAILS=$((FAILS + 1))

echo "=== APPKIT-2-GEOMETRY-GUEST: bezier path oracle ==="
/usr/local/bin/HB-APPKIT-2-bezier-probe > /tmp/appkit-bezier.out 2>/tmp/appkit-bezier.err
RC=$?
grep "^CHECK " /tmp/appkit-bezier.out
grep "^SUMMARY " /tmp/appkit-bezier.out
BEZIER_CHECKS=$(grep -c "^CHECK " /tmp/appkit-bezier.out 2>/dev/null || true)
echo "APPKIT-2-GEOMETRY-GUEST bezier rc=$RC checks=$BEZIER_CHECKS"
[ "$RC" -eq 0 ] || { cat /tmp/appkit-bezier.err; FAILS=$((FAILS + 1)); }
[ "$BEZIER_CHECKS" -eq 23 ] || FAILS=$((FAILS + 1))
grep -q "SUMMARY appkit_nsbezierpath_test fails=0" /tmp/appkit-bezier.out || FAILS=$((FAILS + 1))

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "APPKIT-2-GEOMETRY-GUEST diag_reports=$CORPSES"
[ "$CORPSES" = "0" ] || FAILS=$((FAILS + 1))
echo "APPKIT-2-GEOMETRY-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: APPKIT-2-GEOMETRY-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/gate-cmds.sh"
}

find_qemu() {
    _bin="$1"
    if command -v "$_bin" >/dev/null 2>&1; then
        command -v "$_bin"
        return 0
    fi
    for _dir in /opt/homebrew/bin /usr/local/bin /usr/bin; do
        if [ -x "$_dir/$_bin" ]; then
            echo "$_dir/$_bin"
            return 0
        fi
    done
    gate_die "QEMU binary not found: $_bin"
}

find_edk2() {
    _fd="$1"
    for _dir in /opt/homebrew/share/qemu /usr/local/share/qemu /usr/share/qemu; do
        if [ -f "$_dir/$_fd" ]; then
            echo "$_dir/$_fd"
            return 0
        fi
    done
    gate_die "EDK2 firmware not found: $_fd"
}

run_gate() {
    _arch="$1"
    _out="$OUT_BASE/$_arch"
    mkdir -p "$_out"
    _work="$WORK_DIR/$_arch"
    _sys="$_work/sysroot"
    _mka="arm64"
    [ "$_arch" = "arm64" ] || _mka="x86_64"
    _expected=$(cat "$_out/expected-appkit.sha" 2>/dev/null || true)
    [ -n "$_expected" ] || gate_die "[$_arch] missing expected AppKit fingerprint"
    [ -d "$_sys" ] || gate_die "[$_arch] missing private sysroot $_sys"
    cleanup_gate() {
        [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
        rm -f "$_out/qemu.pid"
    }
    trap cleanup_gate INT TERM EXIT
    cleanup_gate
    rm -f "$_out/serial.log" "$_out/qemu.log"

    gate_acquire_lock
    stage_guest_cmds "$_sys" "$_expected"
    if ! sh "$ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
        --root "$_sys" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1; then
        gate_release_lock
        rm -rf "$_work"
        tail -n 60 "$_out/mkimage.log" >&2
        gate_die "[$_arch] mkimage failed"
    fi
    gate_release_lock
    rm -rf "$_work"
    trap cleanup_gate INT TERM EXIT

    if [ "$_arch" = "arm64" ]; then
        _qemu=$(find_qemu qemu-system-aarch64)
        _bios=$(find_edk2 edk2-aarch64-code.fd)
    else
        _qemu=$(find_qemu qemu-system-x86_64)
        _bios=$(find_edk2 edk2-x86_64-code.fd)
    fi
    echo "=== [$_arch] Cold-booting QEMU ==="
    python3 - "$_arch" "$_out" "$_qemu" "$_bios" << 'PYEOF'
import os, select, subprocess, sys, time

arch, out, qemu_bin, edk2_fw = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")
if arch == "arm64":
    argv = [qemu_bin, "-M", "virt,gic-version=3,highmem=on", "-accel", "hvf", "-cpu", "host",
            "-m", "2G", "-smp", "2", "-bios", edk2_fw,
            "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
            "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
            "-device", "ahci,id=ahci0",
            "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
            "-device", "ide-hd,drive=root,bus=ahci0.0",
            "-device", "virtio-gpu-pci,xres=1280,yres=800"]
else:
    argv = [qemu_bin, "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg",
            "-device", "virtio-rng-pci",
            "-drive", f"file={esp},format=raw,file.locking=off",
            "-drive", f"file={hfs},format=raw,file.locking=off",
            "-drive", f"if=pflash,format=raw,readonly=on,file={edk2_fw}",
            "-device", "virtio-gpu-pci,xres=1280,yres=800"]
argv += ["-device", "virtio-keyboard-pci,id=vkbd", "-device", "virtio-tablet-pci,id=vtab",
         "-device", "virtio-mouse-pci,id=vmouse", "-snapshot", "-display", "none",
         "-monitor", "none", "-no-reboot", "-no-shutdown", "-serial", "stdio"]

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
            if "GATE-OK" in txt or "FAIL: APPKIT-2-GEOMETRY-GUEST" in txt or "panic(" in txt:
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

    gate_assert_serial_clean "$_out/serial.log"
    grep -E "^(CHECK |PASS |FAIL |SUMMARY |APPKIT-2-GEOMETRY-GUEST)" "$_out/serial.log" || true
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] missing GATE-OK in $_out/serial.log" >&2
        tail -n 80 "$_out/serial.log" >&2
        cleanup_gate
        gate_die "guest gate failed on $_arch"
    fi
    cleanup_gate
    trap - INT TERM EXIT
    echo "CHECK $_arch-live-gate: PASS"
}

run_host_tests
if [ "$GATE_HOST_ONLY" = "1" ]; then
    rm -rf "$WORK_DIR"
    echo "APPKIT-2-GEOMETRY-GATE-HOST-PASS"
    exit 0
fi
sh "$ROOT/tools/fleet/host-clang.sh" "$BUILD" || gate_die "native host-clang check failed"
for _a in $GATE_ARCHES; do
    build_arch "$_a"
done
if [ "${BUILD_ONLY:-0}" = "1" ]; then
    rm -rf "$WORK_DIR"
    echo "APPKIT-2-GEOMETRY-GATE-BUILD-PASS"
    exit 0
fi
for _a in $GATE_ARCHES; do
    run_gate "$_a"
done
rm -rf "$WORK_DIR"
echo "APPKIT-2-GEOMETRY-GATE-ALL-PASS"
