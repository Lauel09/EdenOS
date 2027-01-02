#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
#
# HB-P8-PERF-2-vm-jetsam-gate.sh
#
# Dual-arch (Host Mac baseline + arm64 QEMU HVF + amd64 QEMU TCG)
# verification gate for EdenOS P8-PERF-2 (VM compressor, encrypted swap,
# read-only root fallback, and desktop Jetsam protection).

set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../build" && pwd -P)}
PROBE_SRC="$ROOT/tools/tests/HB-P8-PERF-2-vm-jetsam-probe.c"
WORK=${P8_PERF2_WORK:-"$ROOT/out/HB-P8-PERF-2"}
ARCHES=${P8_PERF2_ARCHES:-"arm64 amd64"}
SDK=${SDK:-/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk}
COORD_DIR="$ROOT/out/COORD"
BUILDLOCK="$COORD_DIR/buildlock"
BOOTSLOT="$COORD_DIR/bootslot.p8perf2"
X86_ALLOW="$COORD_DIR/allow-x86-tcg.p8perf2"
CREATED_X86_ALLOW=0

mkdir -p "$WORK" "$COORD_DIR"

cleanup() {
    rm -rf "$BOOTSLOT" 2>/dev/null || true
    if [ "$CREATED_X86_ALLOW" = 1 ]; then
        rm -f "$X86_ALLOW" 2>/dev/null || true
    fi
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    _tries=0
    while ! mkdir "$BUILDLOCK" 2>/dev/null; do
        _tries=$((_tries + 1))
        if [ "$_tries" -gt 120 ]; then
            echo "WARN: stealing stale $BUILDLOCK after 120s" >&2
            rm -rf "$BUILDLOCK"
            mkdir "$BUILDLOCK" 2>/dev/null && break
        fi
        sleep 1
    done
}

release_buildlock() {
    rm -rf "$BUILDLOCK" 2>/dev/null || true
}

check_no_avx() {
    _bin="$1"
    _label="$2"
    _hits=$(/usr/bin/objdump -d "$_bin" 2>/dev/null | awk '
        /^[[:space:]]*[0-9a-f]+:/ {
            for (i = 2; i <= NF; i++) {
                if ($i ~ /^(v[a-z0-9]+|ymm[0-9]|zmm[0-9])$/ &&
                    $i !~ /^(verr|verw|vmcall|vmlaunch|vmresume|vmxoff|vmxon|vmread|vmwrite|vmptrld|vmptrst|vmclear)$/) {
                    print $0
                }
            }
        }' | wc -l | tr -d ' ')
    if [ "$_hits" != "0" ]; then
        echo "FAIL: [$_label] found $_hits AVX/AVX2/FMA instructions in $_bin" >&2
        exit 1
    fi
    echo "PASS: [$_label] AVX/AVX2/FMA instruction count = 0 ($_bin)"
}

echo "=== HB-P8-PERF-2: 1/4 Host Mac baseline ==="
/usr/bin/clang -O2 -Wall -Wextra -isysroot "$SDK" \
    "$PROBE_SRC" -o "$WORK/hb-p8-perf2-probe-host"
"$WORK/hb-p8-perf2-probe-host" --host | tee "$WORK/host-baseline.txt"

echo "=== HB-P8-PERF-2: 2/4 Cross-compiling probe (arm64 + amd64) & ISA hygiene ==="
for _a in $ARCHES; do
    _carch="arm64"; [ "$_a" = "amd64" ] && _carch="x86_64"
    _sr="$BUILD/sysroot-$_a"
    _extra=""
    [ "$_carch" = "x86_64" ] && _extra="-mno-avx -mno-avx2 -mno-fma"

    /usr/bin/clang -arch "$_carch" $_extra -O2 -Wall -Wextra \
        -D__EDENOS__=1 -D__RAVYNOS__=1 \
        -isysroot "$SDK" \
        -mmacosx-version-min=11.0 \
        -c "$PROBE_SRC" -o "$WORK/probe-$_carch.o"

    /usr/bin/clang -arch "$_carch" \
        -Wl,-syslibroot,"$_sr" \
        -L"$_sr/usr/lib" -L"$_sr/usr/lib/system" \
        "$WORK/probe-$_carch.o" \
        -lSystem \
        -o "$WORK/hb-p8-perf2-probe-$_carch"

    _got_arch=$(lipo -archs "$WORK/hb-p8-perf2-probe-$_carch")
    if [ "$_got_arch" != "$_carch" ]; then
        echo "FAIL: expected arch $_carch, got $_got_arch" >&2
        exit 1
    fi
    echo "PASS: [$_a] compiled hb-p8-perf2-probe-$_carch (arch=$_got_arch)"

    if [ "$_carch" = "x86_64" ]; then
        check_no_avx "$WORK/hb-p8-perf2-probe-x86_64" "amd64-probe"
        for _obj in vm_compressor.o vm_compressor_algorithms.o vm_compressor_backing_store.o lz4.o; do
            _f=$(find "${XNU_OBJDIR:-$BUILD/obj-xnu-x86_64}/RELEASE_X86_64" -name "$_obj" 2>/dev/null | head -n 1 || true)
            if [ -n "$_f" ]; then
                check_no_avx "$_f" "amd64-kernel-$_obj"
            fi
        done
    fi
done

run_qemu_case() {
    _arch="$1"
    _case="$2"
    _boot_args="$3"
    _probe_args="$4"
    _carch="arm64"; [ "$_arch" = "amd64" ] && _carch="x86_64"
    _sysroot="$BUILD/sysroot-$_arch"
    _out="$WORK/$_arch-$_case"
    rm -rf "$_out" && mkdir -p "$_out"

    echo "=== HB-P8-PERF-2: [$_arch/$_case] staging probe & building disk image ==="
    acquire_buildlock
    mkdir -p "$_sysroot/usr/local/bin"
    cp -f "$WORK/hb-p8-perf2-probe-$_carch" "$_sysroot/usr/local/bin/hb-p8-perf2-vm-jetsam-probe"
    chmod 755 "$_sysroot/usr/local/bin/hb-p8-perf2-vm-jetsam-probe"

    RAW_IMG="$_out/gate.img"
    sh "$ROOT/tools/mkimage.sh" \
        --arch "$_carch" --format real --root "$_sysroot" \
        --boot-args "$_boot_args" -o "$RAW_IMG" --verify \
        > "$_out/mkimage.log" 2>&1 || {
        release_buildlock
        echo "FAIL: [$_arch/$_case] mkimage failed (see $_out/mkimage.log)" >&2
        tail -n 30 "$_out/mkimage.log" >&2
        exit 1
    }
    release_buildlock

    if [ "$_arch" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
        printf 'HB-P8-PERF-2 %s\n' "$$" > "$X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    QB="$_out/qmp"
    rm -f "${QB}.in" "${QB}.out"
    mkfifo "${QB}.in" "${QB}.out"

    echo "=== HB-P8-PERF-2: [$_arch/$_case] cold-booting QEMU (-m 2G, boot-args='$_boot_args') ==="
    if [ "$_arch" = "arm64" ]; then
        TIMEOUT_S="${P8_TIMEOUT_ARM64:-240}"
        eden_qemu_select arm64 --firmware
        set -- "$EDEN_QEMU_BIN" \
            -M virt,gic-version=3,highmem=on -accel hvf -cpu host -smp 2 -m 2G \
            -bios "$EDEN_QEMU_FW" \
            -device virtio-gpu-pci \
            -device virtio-keyboard-pci,id=vkbd \
            -device virtio-tablet-pci,id=vtab \
            -device virtio-mouse-pci,id=vmouse \
            -chardev "pipe,id=qmp0,path=$QB" -mon chardev=qmp0,mode=control \
            -drive "if=none,id=esp,format=raw,file=$_out/gate.esp.img" \
            -device virtio-blk-device,drive=esp \
            -device ahci,id=ahci0 \
            -drive "if=none,id=root,format=raw,file=$_out/gate.hfs.img" \
            -device ide-hd,drive=root,bus=ahci0.0 \
            -display none -monitor none -no-reboot -serial stdio
    else
        TIMEOUT_S="${P8_TIMEOUT_AMD64:-540}"
        eden_qemu_select amd64 --firmware
        set -- "$EDEN_QEMU_BIN" \
            -M q35 -cpu Penryn -m 2G -accel tcg \
            -vga none -device VGA,xres=1280,yres=800 \
            -device virtio-rng-pci \
            -device virtio-keyboard-pci,id=vkbd \
            -device virtio-tablet-pci,id=vtab \
            -device virtio-mouse-pci,id=vmouse \
            -chardev "pipe,id=qmp0,path=$QB" -mon chardev=qmp0,mode=control \
            -drive "file=$_out/gate.esp.img,format=raw,file.locking=off" \
            -drive "file=$_out/gate.hfs.img,format=raw,file.locking=off" \
            -drive "if=pflash,format=raw,readonly=on,file=$EDEN_QEMU_FW" \
            -snapshot -display none -monitor none -no-reboot -no-shutdown -serial stdio
    fi

    /usr/bin/python3 -u - "$_arch" "$_case" "$_out" "$QB" "$TIMEOUT_S" "$_probe_args" "$@" << 'PY'
import json, os, re, select, subprocess, sys, time

arch, case, out, qb, timeout_s, probe_args = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4], int(sys.argv[5]), sys.argv[6]
cmd = sys.argv[7:]
is_arm = (arch == "arm64")

serial_f = open(os.path.join(out, "serial.log"), "wb")
qemu_err = open(os.path.join(out, "qemu.err"), "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=qemu_err)

qw = os.open(qb + ".in", os.O_RDWR)
qr = os.open(qb + ".out", os.O_RDWR)
qbuf = b""

def qrl():
    global qbuf
    while b"\n" not in qbuf:
        chunk = os.read(qr, 4096)
        if not chunk:
            raise RuntimeError("QMP EOF")
        qbuf += chunk
    line, qbuf = qbuf.split(b"\n", 1)
    return json.loads(line.decode("utf-8", "replace"))

def qcmd(obj):
    os.write(qw, (json.dumps(obj) + "\n").encode("utf-8"))
    while True:
        m = qrl()
        if "return" in m:
            return m["return"]
        if "error" in m:
            raise RuntimeError(f"QMP error: {m['error']}")

qrl()
qcmd({"execute": "qmp_capabilities"})

sbuf = bytearray()
def pump(sec):
    end = time.monotonic() + sec
    while time.monotonic() < end:
        rem = max(0.01, min(0.15, end - time.monotonic()))
        r, _, _ = select.select([proc.stdout], [], [], rem)
        if r:
            chunk = os.read(proc.stdout.fileno(), 8192)
            if not chunk:
                break
            serial_f.write(chunk)
            serial_f.flush()
            sbuf.extend(chunk)

def wait_for(marker, deadline):
    m = marker.encode("utf-8") if isinstance(marker, str) else marker
    while time.monotonic() < deadline:
        if m in sbuf:
            return True
        if proc.poll() is not None:
            return False
        pump(0.15)
    return m in sbuf

def run_cmd(sh_cmd, tag, max_s=180):
    token = f"__DONE_{tag}__"
    pat = re.compile(rf"(?m)^{re.escape(token)}:(\d+)\r*$")
    start = len(sbuf)
    proc.stdin.write(("\x15" + sh_cmd + f"; echo {token}:$?\n").encode("utf-8"))
    proc.stdin.flush()
    dl = time.monotonic() + max_s
    while time.monotonic() < dl:
        tail_s = sbuf[start:].decode("utf-8", "replace")
        m = pat.search(tail_s)
        if m:
            return int(m.group(1)), tail_s
        if proc.poll() is not None:
            return -1, tail_s
        pump(0.15)
    return -2, sbuf[start:].decode("utf-8", "replace")

fails = 0
def check(name, cond, detail):
    global fails
    status = "PASS" if cond else "FAIL"
    if not cond:
        fails += 1
    print(f"  [{arch}/{case}] {status} {name}: {detail}")

try:
    boot_dl = time.monotonic() + (100 if is_arm else 360)
    ok = wait_for("login:", boot_dl) or wait_for("sh-", time.monotonic() + 10)
    check("BOOT_TO_SHELL", ok, "reached login/shell prompt")
    if not ok:
        raise RuntimeError("Failed to boot to login/shell")

    if b"login:" in sbuf:
        proc.stdin.write(b"root\n")
        proc.stdin.flush()
        wait_for("# ", time.monotonic() + 25)
    proc.stdin.write(b"exec /bin/sh\n")
    proc.stdin.flush()
    pump(0.4 if is_arm else 1.0)

    # Ensure /private/var/vm exists for writable swapfile0 test
    if case == "writable":
        run_cmd("mkdir -p /private/var/vm", "mkvm", 20)

    probe_cmd = "/usr/local/bin/hb-p8-perf2-vm-jetsam-probe"
    if probe_args:
        probe_cmd += " " + probe_args

    rc, txt = run_cmd(probe_cmd, "probe", 180 if is_arm else 420)
    with open(os.path.join(out, "probe.txt"), "w") as f:
        f.write(txt)

    for line in txt.splitlines():
        s = line.strip()
        if s.startswith(("PASS:", "FAIL:", "INFO:", "HB-P8-PERF-2-PROBE:")):
            print(f"    [{arch}/{case}] {s}")

    check("PROBE_EXIT_ZERO", rc == 0, f"rc={rc}")
    check("PROBE_PASS_MARKER", "HB-P8-PERF-2-PROBE: PASS FAILS=0" in txt, "expected PASS FAILS=0")

    # Check corpses / crash logs inside guest
    rc_c, txt_c = run_cmd("find /cores /Library/Logs/DiagnosticReports -type f 2>/dev/null | wc -l", "corpses", 20)
    corpse_cnt = 0
    for line in txt_c.splitlines():
        s = line.strip()
        if s.isdigit():
            corpse_cnt = int(s)
            break
    check("ZERO_CORPSES", corpse_cnt == 0, f"corpses={corpse_cnt}")

    # Check full serial log for kernel panics / no victim!
    full_serial = sbuf.decode("utf-8", "replace")
    panic_hit = any(tok in full_serial for tok in (
        "panic(cpu",
        "Debugger called:",
        "memorystatus_jetsam_thread: no victim!",
        "Kernel Panic",
    ))
    check("ZERO_PANICS", not panic_hit, f"panic_detected={panic_hit}")

finally:
    try:
        qcmd({"execute": "quit"})
    except Exception:
        pass
    try:
        proc.terminate()
        proc.wait(timeout=10)
    except Exception:
        try:
            proc.kill()
        except Exception:
            pass
    os.close(qw)
    os.close(qr)
    serial_f.close()
    qemu_err.close()

print(f"=== [{arch}/{case}] SUMMARY: FAILS={fails} ===")
sys.exit(0 if fails == 0 else 1)
PY
}

echo "=== HB-P8-PERF-2: 3/4 Running dual-arch writable + R/O fallback QEMU gates ==="
for _a in $ARCHES; do
    run_qemu_case "$_a" "writable" "serial=3" ""
    run_qemu_case "$_a" "ro-fallback" "serial=3 vm_compressor=2" "--ro-check"
done

echo "=== HB-P8-PERF-2: 4/4 ALL GATES PASSED (FAILS=0) ==="
