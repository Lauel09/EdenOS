#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P1-LIVE-3b-beacon-gate.sh -- Dual-arch hygiene + host/guest privacy & search
# gate for Beacon.app (Harmony Global Search).
#
# Usage:
#   sh tools/tests/HB-P1-LIVE-3b-beacon-gate.sh [--arch arm64|amd64|both] [--host-only]
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "P1-LIVE-3b-beacon" "$@"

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

assert_beacon_checks() {
    _log="$1"
    _label="$2"
    grep -q "CHECK BEACON_PRIVACY_DEFAULT_OFF: 1" "$_log" || gate_die "[$_label] missing CHECK BEACON_PRIVACY_DEFAULT_OFF: 1"
    grep -q "CHECK BEACON_ZERO_NET_SOCKETS: 1" "$_log" || gate_die "[$_label] missing CHECK BEACON_ZERO_NET_SOCKETS: 1"
    grep -q "CHECK BEACON_APPS_FOUND: 1" "$_log" || gate_die "[$_label] missing CHECK BEACON_APPS_FOUND: 1"
    grep -q "CHECK BEACON_FILE_SEARCH_OK: 1" "$_log" || gate_die "[$_label] missing CHECK BEACON_FILE_SEARCH_OK: 1"
    grep -q "CHECK BEACON_CALC_OK: 1" "$_log" || gate_die "[$_label] missing CHECK BEACON_CALC_OK: 1"
    grep -q "CHECK BEACON_RANKING_OK: 1" "$_log" || gate_die "[$_label] missing CHECK BEACON_RANKING_OK: 1"
    grep -q "CHECK BEACON_THEME_OK: 1" "$_log" || gate_die "[$_label] missing CHECK BEACON_THEME_OK: 1"
    grep -q "CHECK BEACON_COLD_PAINT_OK: 1" "$_log" || gate_die "[$_label] missing CHECK BEACON_COLD_PAINT_OK: 1"
    grep -q "CHECK BEACON_FORWARD_TYPING_OK: 1" "$_log" || gate_die "[$_label] missing CHECK BEACON_FORWARD_TYPING_OK: 1"
    grep -q "CHECK BEACON_ESC_RESET_OK: 1" "$_log" || gate_die "[$_label] missing CHECK BEACON_ESC_RESET_OK: 1"
    grep -q "CHECK BEACON_CALC_RENDER_OK: 1" "$_log" || gate_die "[$_label] missing CHECK BEACON_CALC_RENDER_OK: 1"
    grep -q "CHECK BEACON_REOPEN_OK: 1" "$_log" || gate_die "[$_label] missing CHECK BEACON_REOPEN_OK: 1"
    grep -q "CHECK BEACON_TOGGLE_OK: 1" "$_log" || gate_die "[$_label] missing CHECK BEACON_TOGGLE_OK: 1"
    grep -q "BEACON_SELF_TEST_RESULT=PASS FAILS=0" "$_log" || gate_die "[$_label] missing FAILS=0"
    echo "OK [$_label] Beacon --self-test PASS (privacy=OFF, net_sockets=0, apps+files+calc+cold-paint+forward-typing+esc-reset=OK, FAILS=0)"
}

gate_info "Building & staging Beacon.app (arm64 + amd64)"
gate_acquire_lock
make -C "$GATE_ROOT/Applications/Beacon" stage > "$GATE_OUT/build.log" 2>&1 || {
    tail -n 60 "$GATE_OUT/build.log" >&2
    gate_die "make -C Applications/Beacon stage failed"
}
gate_release_lock

for _a in arm64 amd64; do
    _bin="$GATE_BUILD/sysroot-$_a/System/Applications/Beacon.app/Contents/MacOS/Beacon"
    [ -x "$_bin" ] || gate_die "Staged binary missing: $_bin"
    gate_verify_bin "$_a" "$_bin"
done

seed_fixture_app() {
    _bundle="$1"
    _display_name="$2"
    _bundle_id="$3"
    if [ ! -f "$_bundle/Contents/Info.plist" ]; then
        if [ -L "$_bundle" ] || [ -e "$_bundle" ]; then
            rm -rf "$_bundle"
        fi
        mkdir -p "$_bundle/Contents/MacOS"
        cat > "$_bundle/Contents/Info.plist" << PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>CFBundleDisplayName</key>
	<string>${_display_name}</string>
	<key>CFBundleExecutable</key>
	<string>${_display_name}</string>
	<key>CFBundleIdentifier</key>
	<string>${_bundle_id}</string>
	<key>CFBundleName</key>
	<string>${_display_name}</string>
	<key>CFBundlePackageType</key>
	<string>APPL</string>
</dict>
</plist>
PLIST
    fi
}

prepare_host_sysroot() {
    _real_sys="$1"
    _fixture="$GATE_OUT/host-sysroot"
    if [ -f "$_real_sys/System/Applications/Pulse.app/Contents/Info.plist" ] && \
       [ -f "$_real_sys/System/Applications/System Settings.app/Contents/Info.plist" ] && \
       [ -f "$_real_sys/System/Library/CoreServices/Atlas.app/Contents/Info.plist" ]; then
        printf '%s\n' "$_real_sys"
        return 0
    fi

    rm -rf "$_fixture"
    for _sub in Applications System/Applications System/Library/CoreServices; do
        mkdir -p "$_fixture/$_sub"
        if [ -d "$_real_sys/$_sub" ]; then
            for _entry in "$_real_sys/$_sub"/*.app; do
                [ -d "$_entry" ] || continue
                [ -f "$_entry/Contents/Info.plist" ] || continue
                ln -s "$_entry" "$_fixture/$_sub/$(basename -- "$_entry")"
            done
        fi
    done

    seed_fixture_app "$_fixture/System/Applications/Pulse.app" "Pulse" "org.edenos.Pulse"
    seed_fixture_app "$_fixture/System/Applications/System Settings.app" "System Settings" "com.apple.systempreferences"
    seed_fixture_app "$_fixture/System/Library/CoreServices/Atlas.app" "Atlas" "com.apple.finder"
    printf '%s\n' "$_fixture"
}

gate_info "[host] Running Beacon --self-test on host macOS"
_HOST_ARCH=$(uname -m)
case "$_HOST_ARCH" in
    arm64|aarch64) _host_sysroot_arch="arm64" ;;
    x86_64|amd64)  _host_sysroot_arch="amd64" ;;
    *) gate_die "[host] unsupported host arch '$_HOST_ARCH'" ;;
esac
_host_bin="$GATE_BUILD/sysroot-${_host_sysroot_arch}/System/Applications/Beacon.app/Contents/MacOS/Beacon"
_host_sysroot=$(prepare_host_sysroot "$GATE_BUILD/sysroot-${_host_sysroot_arch}")
if ! "$_host_bin" --self-test --sysroot "$_host_sysroot" > "$GATE_OUT/host-selftest.log" 2>&1; then
    cat "$GATE_OUT/host-selftest.log" >&2
    gate_die "[host] Beacon --self-test exited non-zero"
fi
assert_beacon_checks "$GATE_OUT/host-selftest.log" "host"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    echo "HB-P1-LIVE-3B-BEACON-GATE-HOST-PASS"
    exit 0
fi

stage_guest_cmds() {
    _root="$1"
    mkdir -p "$_root/usr/local/share"
    cat > "$_root/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P1-LIVE-3b-GUEST: Running Beacon --self-test ==="
/System/Applications/Beacon.app/Contents/MacOS/Beacon --self-test
RC=$?
echo "P1-LIVE-3b-GUEST beacon_rc=$RC"
[ "$RC" -eq 0 ] || FAILS=$((FAILS + 1))

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips /tmp/*.crash /tmp/*.ips 2>/dev/null | wc -l | tr -d ' ')
echo "P1-LIVE-3b-GUEST CORPSES=$CORPSES"
[ "$CORPSES" = "0" ] || FAILS=$((FAILS + 1))

echo "P1-LIVE-3b-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P1-LIVE-3b-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_root/usr/local/share/gate-cmds.sh"
}

run_guest_gate() {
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
    sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 256 \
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
            if "GATE-OK" in txt or "FAIL: P1-LIVE-3b-GUEST" in txt or "panic(" in txt:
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

    tr -d '\r' < "$_out/serial.log" > "$_out/guest-clean.txt"
    assert_beacon_checks "$_out/guest-clean.txt" "guest-$_arch"

    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P1-LIVE-3B-BEACON-GATE PASS ==="
}

for _a in $GATE_ARCHES; do
    run_guest_gate "$_a"
done
echo "HB-P1-LIVE-3B-BEACON-GATE-ALL-PASS"
