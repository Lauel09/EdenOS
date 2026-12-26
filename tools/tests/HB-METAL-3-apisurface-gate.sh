#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# HB-METAL-3-apisurface-gate.sh -- APP-SHARED-METAL-3 host + arm64 HVF
# gate for the Metal selector coverage scanner and scoreboard app scan.
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "METAL-3-apisurface" "$@"

ROOT="$GATE_ROOT"
BUILD="$GATE_BUILD"
TC="$GATE_TC"
OUT_BASE="$GATE_OUT"
mkdir -p "$OUT_BASE"

run_host_tests() {
    _cc=$(command -v clang)
    echo "=== [host] Metal selector coverage scanner ==="
    "$_cc" -Wall -Wextra -framework Foundation -framework Metal \
        "$ROOT/tools/tests/metal/apisurface.c" -o "$OUT_BASE/apisurface-host"
    "$OUT_BASE/apisurface-host" > "$OUT_BASE/apisurface-host.tsv" 2> "$OUT_BASE/apisurface-host.err"
    grep -q "^protocol methods" "$OUT_BASE/apisurface-host.tsv"
    _n=$(awk -F '\t' '$1 == "protocol methods" { print $2 }' "$OUT_BASE/apisurface-host.tsv")
    [ "$_n" -gt 100 ] || { echo "FAIL: protocol methods $_n" >&2; return 1; }
    grep -q "^all	MTLDevice	" "$OUT_BASE/apisurface-host.tsv"
    _self=$(cd "$OUT_BASE" && pwd -P)/apisurface-host
    "$_self" "$_self" > "$OUT_BASE/apisurface-self.tsv" 2> "$OUT_BASE/apisurface-self.err"
    grep -q "^image	apisurface-host	" "$OUT_BASE/apisurface-self.tsv"
    echo "CHECK host-metal-3-apisurface: PASS (${_n} protocol methods)"
}

build_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"
    _tr="$EDEN_TRIPLE"
    _sys="$EDEN_SYSROOT"
    _sdk="$EDEN_SDK"
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"
        _extra_cflags=""
        [ -d "$_sdk" ] || _sdk="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
    else
        _ta="x86_64"
        _extra_cflags="-march=penryn -mno-avx -mno-avx2 -mno-fma"
        _sdk="$ROOT/out/amd64-sdk"
        [ -d "$_sdk" ] || _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk"
    fi
    mkdir -p "$_sys/usr/local/bin" "$_sys/usr/local/share"
    _common="$_extra_cflags --sysroot=$_sdk -mmacosx-version-min=10.15 -O2 -std=c11 -Wall -Wextra --ld-path=$TC/usr/bin/ld64 -L$_sdk/usr/lib/system -L$_sys/usr/lib -F$_sys/System/Library/Frameworks -F$_sys/System/Library/PrivateFrameworks"
    echo "=== [$_arch] Building Metal selector coverage scanner ==="
    # shellcheck disable=SC2086
    "$TC/usr/bin/clang" -arch "$_ta" --target="$_tr" $_common \
        -o "$_sys/usr/local/bin/HB-METAL-3-apisurface" \
        "$ROOT/tools/tests/metal/apisurface.c" -framework Foundation -framework Metal -lobjc -lSystem
    chmod 755 "$_sys/usr/local/bin/HB-METAL-3-apisurface"
    gate_verify_bin "$_arch" "$_sys/usr/local/bin/HB-METAL-3-apisurface"
    mkdir -p "$_sys/usr/local/lib"
    "$TC/usr/bin/clang" -arch "$_ta" --target="$_tr" $_common -fobjc-arc -dynamiclib \
        -o "$_sys/usr/local/lib/libHB-METAL-3-fixture.dylib" \
        "$ROOT/tools/tests/metal/selref_fixture.m" \
        -framework Foundation -lobjc -lSystem -Wl,-install_name,/usr/local/lib/libHB-METAL-3-fixture.dylib
    chmod 755 "$_sys/usr/local/lib/libHB-METAL-3-fixture.dylib"
    echo "CHECK $_arch-build-verify: PASS"
}

stage_guest_cmds() {
    _sys="$1"
    mkdir -p "$_sys/usr/local/share"
    cat > "$_sys/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0
echo "=== METAL-3-GUEST: selector coverage ==="
/usr/local/bin/HB-METAL-3-apisurface > /tmp/apisurface.tsv 2>/tmp/apisurface.err
RC=$?
echo "METAL-3-GUEST scanner rc=$RC"
[ "$RC" -eq 0 ] || FAILS=$((FAILS + 1))
if [ -s /tmp/apisurface.tsv ]; then
    N=$(awk -F '\t' '$1 == "protocol methods" { print $2 }' /tmp/apisurface.tsv)
    OURS=$(awk -F '\t' '$1 == "all" && $4 == "ours" { c++ } END { print c + 0 }' /tmp/apisurface.tsv)
    MISS=$(awk -F '\t' '$1 == "all" && ($4 == "MISSING" || $4 == "MISSING(no class)") { c++ } END { print c + 0 }' /tmp/apisurface.tsv)
    NOPROTO=$(awk -F '\t' '$1 == "noproto" { c++ } END { print c + 0 }' /tmp/apisurface.tsv)
    echo "METAL-3-GUEST protocol_methods=$N ours=$OURS missing=$MISS noproto=$NOPROTO"
    awk -F '\t' '$1 == "all" && ($4 == "MISSING" || $4 == "MISSING(no class)") { print "METAL-3-GUEST missing_selector " $2 " " $3 }' /tmp/apisurface.tsv
    awk -F '\t' '$1 == "noproto" { print "METAL-3-GUEST missing_protocol " $2 }' /tmp/apisurface.tsv
    [ "${N:-0}" -gt 100 ] || FAILS=$((FAILS + 1))
    [ "${OURS:-0}" -gt 0 ] || FAILS=$((FAILS + 1))
else
    FAILS=$((FAILS + 1))
fi
/usr/local/bin/HB-METAL-3-apisurface /usr/local/lib/libHB-METAL-3-fixture.dylib > /tmp/apisurface-fix.tsv 2>/dev/null
RC2=$?
echo "METAL-3-GUEST fixture rc=$RC2"
[ "$RC2" -eq 0 ] || FAILS=$((FAILS + 1))
grep -q "^image	libHB-METAL-3-fixture.dylib	" /tmp/apisurface-fix.tsv || FAILS=$((FAILS + 1))
REFS=$(awk -F '\t' '$1 == "ref" { c++ } END { print c + 0 }' /tmp/apisurface-fix.tsv)
OWNREFS=$(awk -F '\t' '$1 == "ref" && $5 == "ours" { c++ } END { print c + 0 }' /tmp/apisurface-fix.tsv)
echo "METAL-3-GUEST fixture refs=$REFS ours=$OWNREFS"
[ "${REFS:-0}" -gt 0 ] || FAILS=$((FAILS + 1))
[ "${OWNREFS:-0}" -gt 0 ] || FAILS=$((FAILS + 1))
CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "METAL-3-GUEST diag_reports=$CORPSES"
[ "$CORPSES" = "0" ] || FAILS=$((FAILS + 1))
echo "METAL-3-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: METAL-3-GUEST FAILS=$FAILS"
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
    gate_arch_vars "$_arch"
    _sys="$EDEN_SYSROOT"
    _mka="arm64"
    [ "$_arch" = "arm64" ] || _mka="x86_64"
    _out="$OUT_BASE/$_arch"
    mkdir -p "$_out"
    cleanup_gate() {
        [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
        rm -f "$_out/qemu.pid"
    }
    trap cleanup_gate INT TERM EXIT
    cleanup_gate
    rm -f "$_out/serial.log" "$_out/qemu.log"

    gate_acquire_lock
    stage_guest_cmds "$_sys"
    sh "$ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
        --root "$_sys" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
    gate_release_lock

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
            if "GATE-OK" in txt or "FAIL: METAL-3-GUEST" in txt or "panic(" in txt:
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
    grep -E "^(PASS |FAIL |SUMMARY |METAL-3-GUEST)" "$_out/serial.log" || true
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
    echo "METAL-3-APISURFACE-GATE-HOST-PASS"
    exit 0
fi
for _a in $GATE_ARCHES; do
    build_arch "$_a"
done
if [ "${BUILD_ONLY:-0}" = "1" ]; then
    echo "METAL-3-APISURFACE-GATE-BUILD-PASS"
    exit 0
fi
for _a in $GATE_ARCHES; do
    run_gate "$_a"
done
echo "METAL-3-APISURFACE-GATE-ALL-PASS"
