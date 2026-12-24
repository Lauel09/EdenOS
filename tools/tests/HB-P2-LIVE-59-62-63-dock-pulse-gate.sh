#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P2-LIVE-59-62-63-dock-pulse-gate.sh -- Dual-arch build/hygiene + host/guest
# verification gate for P2-LIVE-62 (Dock zombie reaping + Pulse zombie RSS=0),
# P2-LIVE-59 (Dock hover coalescing), and P2-LIVE-63 (Pulse idle leak fix).
#
# Usage:
#   sh tools/tests/HB-P2-LIVE-59-62-63-dock-pulse-gate.sh [--arch arm64|amd64|both] [--host-only]
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "P2-LIVE-59-62-63-dock-pulse" "$@"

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

    gate_info "Building & staging LaunchServices, Dock, and Pulse ($GATE_ARCHES)"
    gate_acquire_lock

    for _a in $GATE_ARCHES; do
        gate_arch_vars "$_a"
        _sdk=$(resolve_sdk "$_a")
        _sys="$EDEN_SYSROOT"
        _tmp="$GATE_OUT/build-$_a"
        rm -rf "$_tmp" && mkdir -p "$_tmp"

        if [ "$_a" = "amd64" ]; then
            _target="x86_64-apple-darwin19"
            _extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
        else
            _target="arm64-apple-darwin20"
            _extra=""
        fi

        # 1. LaunchServices (LSRegistry.c + LSSharedFileList.c + LSIconCache.c)
        _ls_dir="$GATE_ROOT/Frameworks/CoreServices/LaunchServices"
        _ls_rel="System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/LaunchServices.framework"
        _ls_bin="$_sys/$_ls_rel/Versions/A/LaunchServices"
        mkdir -p "$(dirname -- "$_ls_bin")"
        "$_clang" --target="$_target" --sysroot="$_sdk" -mmacos-version-min=10.15 \
            -O2 -fPIC -Wall -Wextra -Wno-deprecated-declarations -Wno-unused-parameter \
            -Wno-nullability-completeness $_extra \
            -I"$_ls_dir" -I"$GATE_ROOT/Frameworks/CoreServices" -I"$_sys/usr/include" \
            -iframework "$_sdk/System/Library/Frameworks" \
            -iframework "$_sys/System/Library/Frameworks" \
            -F"$_sys/System/Library/Frameworks" \
            --ld-path="$_ld" -shared -dylib \
            -L"$_sys/usr/lib/system" -L"$_sys/usr/lib" -L"$_sdk/usr/lib/system" \
            "$_ls_dir/LSRegistry.c" "$_ls_dir/LSSharedFileList.c" "$_ls_dir/LSIconCache.c" \
            -framework CoreFoundation -lSystem \
            -Wl,-install_name,"/$_ls_rel/Versions/A/LaunchServices" \
            -Wl,-current_version,1141.1.0 -Wl,-compatibility_version,1.0.0 \
            -o "$_tmp/LaunchServices" > "$_tmp/build-ls.log" 2>&1 || {
            cat "$_tmp/build-ls.log" >&2
            gate_release_lock
            gate_die "LaunchServices build failed ($_a)"
        }
        install -m 755 "$_tmp/LaunchServices" "$_ls_bin"
        ln -sfn A "$_sys/$_ls_rel/Versions/Current"
        ln -sfn Versions/A/LaunchServices "$_sys/$_ls_rel/LaunchServices"
        if [ -d "$_sdk/$_ls_rel/Versions/A" ]; then
            install -m 755 "$_tmp/LaunchServices" "$_sdk/$_ls_rel/Versions/A/LaunchServices"
        fi

        # 2. Dock
        _dock_dir="$_sys/System/Library/CoreServices/Dock.app/Contents/MacOS"
        _dock_bin="$_dock_dir/Dock"
        mkdir -p "$_dock_dir" "$_sys/System/Library/LaunchAgents"
        "$_clang" --target="$_target" --sysroot="$_sdk" -mmacos-version-min=10.15 \
            -O2 -Wall -Wextra -Wno-nullability-completeness -Wno-deprecated-declarations $_extra \
            -I"$GATE_ROOT/CoreServices/Dock" \
            -I"$GATE_ROOT/CoreServices/SkyLightServer" \
            -I"$GATE_ROOT/Frameworks" \
            -I"$GATE_ROOT/include" \
            -iframework "$_sdk/System/Library/Frameworks" \
            -iframework "$_sys/System/Library/Frameworks" \
            -iframework "$_sys/System/Library/PrivateFrameworks" \
            --ld-path="$_ld" \
            -L"$_sys/usr/lib/system" -L"$_sys/usr/lib" -L"$_sdk/usr/lib/system" \
            -F"$_sys/System/Library/Frameworks" \
            -F"$_sys/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks" \
            -F"$_sys/System/Library/PrivateFrameworks" \
            -o "$_dock_bin" \
            "$GATE_ROOT/CoreServices/Dock/main.m" \
            -lSystem -lobjc -lpthread \
            -framework Foundation -framework CoreFoundation -framework CoreGraphics \
            -framework CoreText -framework CoreUI \
            -framework IOSurface -framework IOKit -framework SkyLight \
            -framework CoreServices -framework LaunchServices \
            > "$_tmp/build-dock.log" 2>&1 || {
            cat "$_tmp/build-dock.log" >&2
            gate_release_lock
            gate_die "Dock build failed ($_a)"
        }
        chmod 755 "$_dock_bin"
        cp -f "$GATE_ROOT/CoreServices/Dock/Info.plist" "$_sys/System/Library/CoreServices/Dock.app/Contents/Info.plist"
        cp -f "$GATE_ROOT/CoreServices/Dock/com.apple.Dock.agent.plist" "$_sys/System/Library/LaunchAgents/com.apple.Dock.agent.plist"

        # 3. Pulse (per-arch Makefile target)
        make -C "$GATE_ROOT/Applications/Pulse" "stage-$_a" > "$GATE_OUT/build-pulse-$_a.log" 2>&1 || {
            tail -n 60 "$GATE_OUT/build-pulse-$_a.log" >&2
            gate_release_lock
            gate_die "make -C Applications/Pulse stage-$_a failed"
        }
    done

    gate_release_lock

    for _a in $GATE_ARCHES; do
        gate_arch_vars "$_a"
        _sys="$EDEN_SYSROOT"
        _ls_bin="$_sys/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/LaunchServices.framework/Versions/A/LaunchServices"
        _dock_bin="$_sys/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock"
        _pulse_bin="$_sys/System/Applications/Pulse.app/Contents/MacOS/Pulse"
        for _b in "$_ls_bin" "$_dock_bin" "$_pulse_bin"; do
            [ -f "$_b" ] || gate_die "Staged binary missing: $_b"
            gate_verify_bin "$_a" "$_b"
        done
    done
}

run_host_tests() {
    gate_info "[host] Running Pulse zombie/leak and Dock reap/hover tests on host macOS"
    _hbin_pulse="$GATE_OUT/host_p2_live62_pulse_test"
    _hbin_pulse_asan="$GATE_OUT/host_p2_live62_pulse_test_asan"
    _hbin_dock_asan="$GATE_OUT/host_p2_live59_62_dock_test_asan"

    clang -fobjc-arc -Wall -Wextra -Werror -O2 \
        -I"$GATE_ROOT/Applications/Pulse" \
        "$GATE_ROOT/Applications/Pulse/PLMetrics.m" \
        "$GATE_ROOT/tools/tests/apitests/pulse/p2_live62_zombie_rss_test.m" \
        -framework Foundation -o "$_hbin_pulse" || gate_die "[host] pulse test compile failed"
    "$_hbin_pulse" || gate_die "[host] pulse test failed"

    clang -fobjc-arc -Wall -Wextra -Werror -fsanitize=address -g \
        -I"$GATE_ROOT/Applications/Pulse" \
        "$GATE_ROOT/Applications/Pulse/PLMetrics.m" \
        "$GATE_ROOT/tools/tests/apitests/pulse/p2_live62_zombie_rss_test.m" \
        -framework Foundation -o "$_hbin_pulse_asan" || gate_die "[host] pulse ASan compile failed"
    ASAN_OPTIONS=quarantine_size_mb=1 "$_hbin_pulse_asan" || gate_die "[host] pulse ASan test failed"

    clang -Wall -Wextra -Werror -fsanitize=address -g \
        "$GATE_ROOT/tools/tests/unittests/dock/p2_live59_62_dock_test.c" \
        -o "$_hbin_dock_asan" || gate_die "[host] dock ASan compile failed"
    "$_hbin_dock_asan" || gate_die "[host] dock ASan test failed"

    # Verify Dock source invariants (SIGCHLD reaping + coalesced hover + no sync render in HID callback)
    grep -q "SIGCHLD" "$GATE_ROOT/CoreServices/Dock/main.m" || gate_die "[host] Dock missing SIGCHLD handler"
    grep -q "dock_reap_children" "$GATE_ROOT/CoreServices/Dock/main.m" || gate_die "[host] Dock missing dock_reap_children"
    grep -q "dock_layout_hash_locked" "$GATE_ROOT/CoreServices/Dock/main.m" || gate_die "[host] Dock missing layout hash dedup"
    echo "OK [host] P2-LIVE-59/62/63 host checks PASS (FAILS=0)"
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

    _apple_sdk=$(xcrun --sdk macosx --show-sdk-path)
    if [ "$_a" = "amd64" ]; then
        _carch="x86_64"
    else
        _carch="arm64"
    fi
    /usr/bin/clang -arch "$_carch" -O2 -fobjc-arc -Wall -Wextra -Werror \
        -Wno-deprecated-declarations $_extra \
        -mmacosx-version-min=11.0 -isysroot "$_apple_sdk" \
        -I"$GATE_ROOT/Applications/Pulse" \
        "$GATE_ROOT/Applications/Pulse/PLMetrics.m" \
        "$GATE_ROOT/tools/tests/apitests/pulse/p2_live62_zombie_rss_test.m" \
        -framework Foundation \
        -o "$_stage/usr/local/bin/p2_live62_zombie_rss_test" || gate_die "[$_a] guest pulse test build failed"
    gate_verify_bin "$_a" "$_stage/usr/local/bin/p2_live62_zombie_rss_test"

    "$_clang" --target="$_target" --sysroot="$_sdk" -mmacos-version-min=10.15 \
        -O2 -Wall -Wextra -Wno-nullability-completeness -Wno-deprecated-declarations $_extra \
        -I"$_sys/usr/include" \
        --ld-path="$_ld" \
        -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
        "$GATE_ROOT/tools/tests/unittests/dock/p2_live59_62_dock_test.c" \
        -lSystem \
        -o "$_stage/usr/local/bin/p2_live59_62_dock_test" || gate_die "[$_a] guest dock test build failed"

    chmod 755 "$_stage/usr/local/bin/p2_live62_zombie_rss_test" \
              "$_stage/usr/local/bin/p2_live59_62_dock_test"
}

stage_guest_cmds() {
    _root="$1"
    cat > "$_root/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P2-LIVE-59-62-63-GUEST: Running Pulse zombie RSS=0 & 65-cycle idle leak test ==="
/usr/local/bin/p2_live62_zombie_rss_test
RC=$?
echo "P2-LIVE-59-62-63-GUEST pulse_zombie_leak_rc=$RC"
[ "$RC" -eq 0 ] || FAILS=$((FAILS + 1))

echo "=== P2-LIVE-59-62-63-GUEST: Running Dock reap & hover coalescing test ==="
/usr/local/bin/p2_live59_62_dock_test
RC=$?
echo "P2-LIVE-59-62-63-GUEST dock_reap_hover_rc=$RC"
[ "$RC" -eq 0 ] || FAILS=$((FAILS + 1))

echo "=== P2-LIVE-59-62-63-GUEST: Running Pulse --self-test ==="
/System/Applications/Pulse.app/Contents/MacOS/Pulse --self-test
RC=$?
echo "P2-LIVE-59-62-63-GUEST pulse_selftest_rc=$RC"
[ "$RC" -eq 0 ] || FAILS=$((FAILS + 1))

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips /tmp/*.crash /tmp/*.ips 2>/dev/null | wc -l | tr -d ' ')
echo "P2-LIVE-59-62-63-GUEST CORPSES=$CORPSES"
[ "$CORPSES" = "0" ] || FAILS=$((FAILS + 1))

echo "P2-LIVE-59-62-63-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P2-LIVE-59-62-63-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_root/usr/local/share/gate-cmds.sh"
}

run_guest_gate() {
    _arch="$1"
    _out="$GATE_OUT/$_arch"
    mkdir -p "$_out"
    gate_arch_vars "$_arch"
    _sys="$EDEN_SYSROOT"

    if [ "$_arch" = "arm64" ]; then
        _mka="arm64"
        _qbin=$(command -v qemu-system-aarch64 2>/dev/null || true)
        [ -n "$_qbin" ] || gate_die "qemu-system-aarch64 not found in PATH"
        _edk2=$(find_edk2 "$_qbin" "edk2-aarch64-code.fd") || gate_die "edk2-aarch64-code.fd not found"
    else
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
    build_guest_tests "$_arch" "$_stage"
    stage_guest_cmds "$_stage"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 256 \
        --root "$_stage" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1 || {
        tail -n 60 "$_out/mkimage.log" >&2
        rm -rf "$_stage"
        gate_release_lock
        gate_die "[$_arch] mkimage.sh failed"
    }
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
            if "GATE-OK" in txt or "FAIL: P2-LIVE-59-62-63-GUEST" in txt or "panic(" in txt:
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
    grep -q "P2-LIVE-59-62-63-GUEST FAILS=0" "$_out/serial.log" || {
        tail -n 80 "$_out/serial.log" >&2
        gate_die "[$_arch] missing P2-LIVE-59-62-63-GUEST FAILS=0"
    }
    grep -q "CHECK PULSE_RESIZE_NO_OCCLUSION_OK: 1" "$_out/serial.log" || {
        tail -n 80 "$_out/serial.log" >&2
        gate_die "[$_arch] missing CHECK PULSE_RESIZE_NO_OCCLUSION_OK: 1"
    }
    grep -q "GATE-OK" "$_out/serial.log" || {
        tail -n 80 "$_out/serial.log" >&2
        gate_die "[$_arch] missing GATE-OK"
    }
    grep -E "PASS:|CHECK PULSE_|idle_loop|dock_reap|dock_hover|PULSE_SELF_TEST_RESULT|CORPSES=|FAILS=|GATE-OK" "$_out/serial.log" || true
    echo "OK [$_arch] P2-LIVE-59/62/63 guest gate PASS (FAILS=0)"
}

build_and_stage_all
run_host_tests

if [ "$GATE_HOST_ONLY" = "1" ]; then
    echo "HB-P2-LIVE-59-62-63-DOCK-PULSE-GATE-HOST-PASS"
    exit 0
fi

for _a in $GATE_ARCHES; do
    run_guest_gate "$_a"
done

echo "HB-P2-LIVE-59-62-63-DOCK-PULSE-GATE-PASS"
