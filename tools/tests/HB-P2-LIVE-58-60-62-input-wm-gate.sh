#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P2-LIVE-58-60-62-input-wm-gate.sh -- Dual-arch build/hygiene + host ASan +
# arm64 HVF guest verification gate for:
#   - P1-LIVE-62 / P2-LIVE-27 (hidd + SkyLightServer scroll-wheel plumbing)
#   - P2-LIVE-60 (minimized window ghost restore on kCGSOrderAbove / desktop click)
#   - P2-LIVE-58 (hardware cursor hotspot coordinate alignment)
#
# Usage:
#   sh tools/tests/HB-P2-LIVE-58-60-62-input-wm-gate.sh [--arch arm64] [--host-only]
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "P2-LIVE-58-60-62-input-wm" "$@"

mkdir -p "$GATE_OUT"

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

resolve_sdk() {
    _a="$1"
    gate_arch_vars "$_a"
    if [ "$_a" = "amd64" ] && [ -d "$GATE_ROOT/out/amd64-sdk/usr/include" ]; then
        echo "$GATE_ROOT/out/amd64-sdk"
        return 0
    fi
    if [ -d "$EDEN_SDK/usr/include" ] || [ -d "$EDEN_SDK/System/Library/Frameworks" ]; then
        echo "$EDEN_SDK"
        return 0
    fi
    if [ -d "$GATE_ROOT/out/${_a}-sdk" ]; then
        echo "$GATE_ROOT/out/${_a}-sdk"
        return 0
    fi
    echo "$EDEN_SYSROOT"
}

build_and_stage_all() {
    _clang="$GATE_TC/usr/bin/clang"
    _ld="$GATE_TC/usr/bin/ld64"
    [ -x "$_clang" ] || gate_die "EdenOS clang missing: $_clang"
    [ -x "$_ld" ] || gate_die "EdenOS ld64 missing: $_ld"

    gate_info "Building & staging SkyLightServer and hidd (arm64 + amd64)"
    gate_acquire_lock

    for _a in arm64 amd64; do
        gate_arch_vars "$_a"
        _sdk=$(resolve_sdk "$_a")
        _sys="$EDEN_SYSROOT"
        _tmp="$GATE_OUT/build-$_a"
        mkdir -p "$_tmp/SkyLightServer"
        if [ "$_a" = "amd64" ]; then
            _arch_flags="-arch x86_64 -mno-avx -mno-avx2 -mno-fma"
        else
            _arch_flags="-arch arm64"
        fi

        _sl_dir="$GATE_ROOT/CoreServices/SkyLightServer"
        for _src in SkyLightServer.c CARenderServerCore.c SLBackdropBlur.c SLChromeRender.c SLVulkanCompositor.c; do
            "$_clang" $_arch_flags --sysroot="$_sdk" -mmacos-version-min=10.15 -O2 -std=gnu17 \
                -I"$_sl_dir" -I"$GATE_ROOT/include" -I"$GATE_ROOT/Frameworks" \
                -I"$GATE_ROOT/PrivateFrameworks" -I"$GATE_ROOT/Libraries" -I"$_sys/usr/include" \
                -Wno-nullability-completeness -Wno-incompatible-sysroot -w \
                -c "$_sl_dir/$_src" -o "$_tmp/SkyLightServer/${_src%.c}.o" || {
                gate_release_lock
                gate_die "[$_a] SkyLightServer compile failed: $_src"
            }
        done
        "$_clang" $_arch_flags --sysroot="$_sdk" -mmacos-version-min=10.15 \
            -fuse-ld="$_ld" \
            -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
            -F"$_sys/System/Library/Frameworks" -F"$_sys/System/Library/PrivateFrameworks" \
            -o "$_tmp/SkyLightServer/SkyLightServer" \
            "$_tmp/SkyLightServer/SkyLightServer.o" \
            "$_tmp/SkyLightServer/CARenderServerCore.o" \
            "$_tmp/SkyLightServer/SLBackdropBlur.o" \
            "$_tmp/SkyLightServer/SLChromeRender.o" \
            "$_tmp/SkyLightServer/SLVulkanCompositor.o" \
            -lSystem -lpthread -lvulkan.1 -framework IOKit -framework CoreFoundation \
            -framework IOSurface -framework CoreGraphics -framework CoreText -framework CoreUI || {
            gate_release_lock
            gate_die "[$_a] SkyLightServer link failed"
        }
        codesign -s - --pagesize 4096 --force "$_tmp/SkyLightServer/SkyLightServer"
        mkdir -p "$_sys/System/Library/CoreServices" "$_sys/usr/local/bin"
        cp -f "$_tmp/SkyLightServer/SkyLightServer" "$_sys/System/Library/CoreServices/SkyLightServer"
        cp -f "$_tmp/SkyLightServer/SkyLightServer" "$_sys/usr/local/bin/SkyLightServer"

        _hdir="$GATE_ROOT/Kernel/Extensions/IOHIDFamily/hidd"
        "$_clang" $_arch_flags --sysroot="$_sdk" -mmacos-version-min=10.15 -w -O2 \
            -I"$GATE_ROOT/Kernel/IOKitUser/hid.subproj" \
            -o "$_tmp/hidd" "$_hdir/eden-hidd.c" \
            -framework IOKit -framework CoreFoundation \
            -L"$_sdk/usr/lib" -lSystem -lpthread || {
            gate_release_lock
            gate_die "[$_a] hidd build failed"
        }
        codesign -s - --pagesize 4096 --entitlements "$_hdir/hidd-Entitlements.plist" --force "$_tmp/hidd"
        mkdir -p "$_sys/usr/libexec"
        cp -f "$_tmp/hidd" "$_sys/usr/libexec/hidd"
    done

    gate_release_lock

    for _a in arm64 amd64; do
        gate_arch_vars "$_a"
        _sys="$EDEN_SYSROOT"
        gate_verify_bin "$_a" "$_sys/System/Library/CoreServices/SkyLightServer"
        gate_verify_bin "$_a" "$_sys/usr/libexec/hidd"
    done
}

run_host_tests() {
    gate_info "[host] Running ASan/UBSan unit tests and source invariants"
    sh "$GATE_ROOT/tools/fleet/verify-code.sh" --asan \
        "$GATE_ROOT/tools/tests/unittests/skylight/p2_live58_60_62_skylight_hidd_test.c" \
        || gate_die "[host] ASan unit test failed"

    grep -q "ca_hw_cursor_compute_pos" "$GATE_ROOT/CoreServices/SkyLightServer/CARenderServerCore.c" \
        || gate_die "[host] CARenderServerCore.c missing ca_hw_cursor_compute_pos"
    grep -q "sls_order_should_unminimize" "$GATE_ROOT/CoreServices/SkyLightServer/SkyLightServer.c" \
        || gate_die "[host] SkyLightServer.c missing sls_order_should_unminimize"
    grep -q "sls_window_is_hittable" "$GATE_ROOT/CoreServices/SkyLightServer/SkyLightServer.c" \
        || gate_die "[host] SkyLightServer.c missing sls_window_is_hittable"
    grep -q "sls_select_scroll_target_wid" "$GATE_ROOT/CoreServices/SkyLightServer/SkyLightServer.c" \
        || gate_die "[host] SkyLightServer.c missing sls_select_scroll_target_wid"
    grep -q "eden_hidd_apply_scroll_settings" "$GATE_ROOT/Kernel/Extensions/IOHIDFamily/hidd/eden-hidd.c" \
        || gate_die "[host] eden-hidd.c missing eden_hidd_apply_scroll_settings"

    echo "OK [host] P2-LIVE-58/60/62 host checks PASS (FAILS=0)"
}

build_guest_tests() {
    _a="$1"
    _stage="$2"
    _clang="$GATE_TC/usr/bin/clang"
    _ld="$GATE_TC/usr/bin/ld64"
    gate_arch_vars "$_a"
    _sdk=$(resolve_sdk "$_a")
    _sys="$EDEN_SYSROOT"
    if [ "$_a" = "amd64" ]; then
        _target="x86_64-apple-darwin19"
        _extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    else
        _target="arm64-apple-darwin20"
        _extra=""
    fi

    mkdir -p "$_stage/usr/local/bin" "$_stage/usr/local/share"
    "$_clang" --target="$_target" --sysroot="$_sdk" -mmacos-version-min=10.15 \
        -O2 -Wall -Wextra -Wno-nullability-completeness -Wno-deprecated-declarations $_extra \
        -I"$_sys/usr/include" \
        --ld-path="$_ld" \
        -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
        "$GATE_ROOT/tools/tests/unittests/skylight/p2_live58_60_62_skylight_hidd_test.c" \
        -lSystem \
        -o "$_stage/usr/local/bin/p2_live58_60_62_skylight_hidd_test" \
        || gate_die "[$_a] guest unit test build failed"
    codesign -s - --pagesize 4096 --force "$_stage/usr/local/bin/p2_live58_60_62_skylight_hidd_test"
    gate_verify_bin "$_a" "$_stage/usr/local/bin/p2_live58_60_62_skylight_hidd_test"
    chmod 755 "$_stage/usr/local/bin/p2_live58_60_62_skylight_hidd_test"
}

stage_guest_cmds() {
    _root="$1"
    cat > "$_root/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P2-LIVE-58-60-62-GUEST: Running in-guest SkyLight/hidd unit test ==="
/usr/local/bin/p2_live58_60_62_skylight_hidd_test
RC=$?
echo "P2-LIVE-58-60-62-GUEST unit_test_rc=$RC"
[ "$RC" -eq 0 ] || FAILS=$((FAILS + 1))

echo "=== P2-LIVE-58-60-62-GUEST: Checking staged SkyLightServer + hidd binaries ==="
if [ -x /System/Library/CoreServices/SkyLightServer ] && [ -x /usr/libexec/hidd ]; then
    echo "P2-LIVE-58-60-62-GUEST binaries_present=OK"
else
    echo "P2-LIVE-58-60-62-GUEST binaries_present=FAIL"
    FAILS=$((FAILS + 1))
fi

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips /tmp/*.crash /tmp/*.ips 2>/dev/null | wc -l | tr -d ' ')
echo "P2-LIVE-58-60-62-GUEST CORPSES=$CORPSES"
[ "$CORPSES" = "0" ] || FAILS=$((FAILS + 1))

echo "P2-LIVE-58-60-62-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P2-LIVE-58-60-62-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_root/usr/local/share/gate-cmds.sh"
}

run_guest_gate() {
    _arch="$1"
    [ "$_arch" = "arm64" ] || gate_die "Guest VM boots are restricted to arm64 HVF only"
    _out="$GATE_OUT/$_arch"
    mkdir -p "$_out"
    gate_arch_vars "$_arch"
    _sys="$EDEN_SYSROOT"

    _qbin=$(command -v qemu-system-aarch64 2>/dev/null || true)
    [ -n "$_qbin" ] || gate_die "qemu-system-aarch64 not found in PATH"
    _edk2=$(find_edk2 "$_qbin" "edk2-aarch64-code.fd") || gate_die "edk2-aarch64-code.fd not found"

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
    build_guest_tests "$_arch" "$_stage"
    stage_guest_cmds "$_stage"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 256 \
        --root "$_stage" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1 || {
        tail -n 60 "$_out/mkimage.log" >&2
        rm -rf "$_stage"
        gate_release_lock
        gate_die "[$_arch] mkimage.sh failed"
    }
    rm -rf "$_stage"
    gate_release_lock

    acquire_bootslot
    gate_info "[$_arch] Cold-booting QEMU HVF (slot=$BOOTSLOT)"
    python3 - "$_out" "$_qbin" "$_edk2" << 'PYEOF'
import os, select, subprocess, sys, time

out, qbin, edk2 = sys.argv[1], sys.argv[2], sys.argv[3]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")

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
timeout_s = 240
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
            if "GATE-OK" in txt or "FAIL: P2-LIVE-58-60-62-GUEST" in txt or "panic(" in txt:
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

    cleanup_gate
    trap - INT TERM EXIT

    gate_assert_serial_clean "$_out/serial.log"
    grep -q "P2-LIVE-58-60-62-GUEST FAILS=0" "$_out/serial.log" || {
        tail -n 80 "$_out/serial.log" >&2
        gate_die "[$_arch] missing P2-LIVE-58-60-62-GUEST FAILS=0"
    }
    grep -q "GATE-OK" "$_out/serial.log" || {
        tail -n 80 "$_out/serial.log" >&2
        gate_die "[$_arch] missing GATE-OK"
    }
    grep -E "PASS|binaries_present|CORPSES=|FAILS=|GATE-OK" "$_out/serial.log" || true
    echo "OK [$_arch] P2-LIVE-58/60/62 guest gate PASS (FAILS=0)"
}

build_and_stage_all
run_host_tests

if [ "$GATE_HOST_ONLY" -eq 0 ]; then
    run_guest_gate "arm64"
fi

echo "PASS: HB-P2-LIVE-58-60-62-input-wm-gate (FAILS=0)"
