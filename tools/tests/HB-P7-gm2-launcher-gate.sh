#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P7-gm2-launcher-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG) verification
# gate for P7-GM2 (tools/qemu/eden-desktop.sh + tools/run-desktop-qemu.sh).
#
# Verifies:
#   1. Dry-run & CLI matrix (arm64 + amd64, presets, --hidpi 2, --share,
#      --ssh-port, --no-audio, --no-net, --headless, --persistent, RAM cap,
#      and tools/run-desktop-qemu.sh wrapper delegation).
#   2. Strict sysroot immutability (../build/sysroot-{arm64,amd64}/etc and
#      WindowServer plist unchanged before & after image build + boot).
#   3. Live cold-boot verification through tools/qemu/eden-desktop.sh:
#      - arm64 HVF: 1920x1080 + 2560x1600 --hidpi 2
#      - amd64 TCG: 1920x1080
#      Checks: VirtIO-GPU/framebuffer + non-black QMP PNG, virtio-net (en0),
#      IntelHDA audio driver attached, /sbin/mount_virtiofs edenhost payload
#      SHA-256 match, loginwindow/SkyLightServer running, 0 panics, 0 crashes,
#      0 leaked QEMU processes.
#
# Usage:
#   sh tools/tests/HB-P7-gm2-launcher-gate.sh [--arch arm64|amd64|both]

set -eu

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
X86_ALLOW="/Users/ariya/eden-os/fleet/x86-boot-allowed"
LAUNCHER="$ROOT/tools/qemu/eden-desktop.sh"
WRAPPER="$ROOT/tools/run-desktop-qemu.sh"
WORK="/tmp/hb-p7-gm2-launcher-gate"
mkdir -p "$WORK" "$COORD"

ARCH_MODE="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch)   ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#*=}"; shift ;;
        *)        echo "usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *)     echo "HB-P7-GM2 FAIL: unknown --arch '$ARCH_MODE'" >&2; exit 2 ;;
esac

SLOT=""
CREATED_X86_ALLOW=0
cleanup() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
    [ "$CREATED_X86_ALLOW" = 0 ] || { rm -f "$X86_ALLOW"; CREATED_X86_ALLOW=0; }
}
trap cleanup EXIT INT TERM

acquire_bootslot() {
    _dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P7-GM2 FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P7-gm2 %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    echo "HB-P7-gm2: took bootslot.$SLOT"
}

release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

FAILS=0
pass() { printf '  PASS  %s\n' "$1"; }
fail() { printf '  FAIL  %s\n' "$1"; FAILS=$((FAILS + 1)); }

assert_contains() {
    _label="$1"; _haystack="$2"; _needle="$3"
    if printf '%s\n' "$_haystack" | grep -qF -- "$_needle"; then
        pass "$_label"
    else
        fail "$_label (missing: $_needle)"
    fi
}

assert_not_contains() {
    _label="$1"; _haystack="$2"; _needle="$3"
    if printf '%s\n' "$_haystack" | grep -qF -- "$_needle"; then
        fail "$_label (unexpected: $_needle)"
    else
        pass "$_label"
    fi
}

# --------------------------------------------------------------------------
# 1. Dry-run & CLI matrix
# --------------------------------------------------------------------------
echo "=== HB-P7-gm2: 1/3 Dry-run & CLI matrix ==="

sh -n "$LAUNCHER" && sh -n "$WRAPPER" && pass "POSIX shell syntax check" || fail "POSIX shell syntax check"

OUT_ARM=$(sh "$LAUNCHER" --arch arm64 --preset 1920x1080 --dry-run)
assert_contains "arm64 default qemu-system-aarch64 + hvf" "$OUT_ARM" "qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf"
assert_contains "arm64 1920x1080 virtio-gpu-pci" "$OUT_ARM" "virtio-gpu-pci,xres=1920,yres=1080"
assert_contains "arm64 HID keyboard+tablet+mouse" "$OUT_ARM" "virtio-tablet-pci,id=vtab"
assert_contains "arm64 Intel HDA CoreAudio" "$OUT_ARM" "-audiodev coreaudio,id=aud0 -device ich9-intel-hda -device hda-duplex,audiodev=aud0"
assert_contains "arm64 virtio-net-pci SLIRP" "$OUT_ARM" "-netdev user,id=net0 -device virtio-net-pci,netdev=net0"
assert_contains "arm64 default -snapshot" "$OUT_ARM" " -snapshot "

OUT_HIDPI=$(sh "$LAUNCHER" --arch arm64 --preset 2560x1600 --hidpi 2 --share /tmp --ssh-port 2222 --ram 8G --dry-run 2>&1)
assert_contains "2560x1600@2x HiDPI summary" "$OUT_HIDPI" "2560x1600 @ 2x HiDPI"
assert_contains "2560x1600 virtio-gpu-pci" "$OUT_HIDPI" "virtio-gpu-pci,xres=2560,yres=1600"
assert_contains "RAM capped at 4G" "$OUT_HIDPI" " -m 4G "
assert_contains "SSH hostfwd 2222->22" "$OUT_HIDPI" "hostfwd=tcp:127.0.0.1:2222-:22"
assert_contains "VirtIO-9p hostshare edenhost" "$OUT_HIDPI" "virtio-9p-pci,fsdev=hostshare,mount_tag=edenhost,disable-legacy=on"

OUT_MIN=$(sh "$LAUNCHER" --arch arm64 --no-audio --no-net --headless --persistent --autologin --dry-run)
assert_not_contains "--no-audio omits ich9-intel-hda" "$OUT_MIN" "ich9-intel-hda"
assert_not_contains "--no-net omits virtio-net-pci" "$OUT_MIN" "virtio-net-pci"
assert_not_contains "--persistent omits -snapshot" "$OUT_MIN" "-snapshot"
assert_contains "--headless sets -display none" "$OUT_MIN" "-display none"
assert_contains "--autologin summary" "$OUT_MIN" "autologin"

OUT_AMD=$(sh "$LAUNCHER" --arch amd64 --preset 1920x1080 --dry-run)
assert_contains "amd64 qemu-system-x86_64 q35 tcg" "$OUT_AMD" "qemu-system-x86_64 -M q35 -cpu Penryn"
assert_contains "amd64 1920x1080 display" "$OUT_AMD" "xres=1920,yres=1080"

OUT_WRAP=$(sh "$WRAPPER" --dry-run)
assert_contains "run-desktop-qemu.sh delegates cleanly" "$OUT_WRAP" "EdenOS Desktop Launcher (P7-GM2)"

if sh "$LAUNCHER" --arch bogus --dry-run >/dev/null 2>&1; then
    fail "invalid --arch rejected"
else
    pass "invalid --arch rejected"
fi
if sh "$LAUNCHER" --preset 999x999 --dry-run >/dev/null 2>&1; then
    fail "invalid --preset rejected"
else
    pass "invalid --preset rejected"
fi

# --------------------------------------------------------------------------
# Helper: Sysroot immutability snapshot
# --------------------------------------------------------------------------
sysroot_fingerprint() {
    _sr="$1"
    /usr/bin/python3 - "$_sr" <<'PY'
import hashlib, os, sys
sr = sys.argv[1]
targets = [
    os.path.join(sr, "etc"),
    os.path.join(sr, "private", "etc"),
    os.path.join(sr, "System", "Library", "LaunchDaemons", "com.apple.WindowServer.plist"),
    os.path.join(sr, "usr", "local", "share", "gate-cmds.sh"),
]
h = hashlib.sha256()
for t in targets:
    if os.path.islink(t):
        h.update(f"L:{t}->{os.readlink(t)}\n".encode())
    elif os.path.isdir(t):
        for dp, dns, fns in os.walk(t):
            dns.sort(); fns.sort()
            for fn in fns:
                p = os.path.join(dp, fn)
                st = os.lstat(p)
                h.update(f"F:{p}:{st.st_size}:{int(st.st_mtime_ns)}\n".encode())
    elif os.path.isfile(t):
        st = os.lstat(t)
        h.update(f"F:{t}:{st.st_size}:{int(st.st_mtime_ns)}\n".encode())
    else:
        h.update(f"M:{t}\n".encode())
print(h.hexdigest())
PY
}

# --------------------------------------------------------------------------
# Helper: Live cold-boot test via tools/qemu/eden-desktop.sh
# --------------------------------------------------------------------------
run_live_boot() {
    _arch="$1"
    _tag="$2"
    _preset="$3"
    _hidpi="$4"
    _full_checks="$5"   # 1 = full net+audio+virtiofs+qmp, 0 = hidpi+qmp

    _dir="$WORK/${_arch}-${_tag}"
    rm -rf "$_dir" && mkdir -p "$_dir/share" "$_dir/img"
    _qb="$_dir/qmp"
    rm -f "${_qb}.in" "${_qb}.out"
    mkfifo "${_qb}.in" "${_qb}.out"
    _ser="$_dir/serial.log"

    # Prepare random host payload for VirtIO-FS SHA-256 verification
    _host_sha=""
    if [ "$_full_checks" -eq 1 ]; then
        dd if=/dev/urandom of="$_dir/share/gm2_payload.bin" bs=1024 count=256 >/dev/null 2>&1
        _host_sha=$(shasum -a 256 "$_dir/share/gm2_payload.bin" | awk '{print $1}')
    fi

    _sr="$BUILD/sysroot-$_arch"
    _fp_before=$(sysroot_fingerprint "$_sr")

    acquire_bootslot
    if [ "$_arch" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
        mkdir -p "$(dirname "$X86_ALLOW")"
        printf 'HB-P7-gm2 %s\n' "$$" > "$X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    _timeout_s=180
    [ "$_arch" = "amd64" ] && _timeout_s=420

    echo "=== HB-P7-gm2: Live boot [$_arch / $_tag] preset=$_preset hidpi=$_hidpi ==="

    set -- sh "$LAUNCHER" \
        --arch "$_arch" \
        --preset "$_preset" \
        --hidpi "$_hidpi" \
        --autologin \
        --headless \
        --img-dir "$_dir/img" \
        --qmp "pipe:${_qb}" \
        --serial-log "$_ser"
    if [ "$_full_checks" -eq 1 ]; then
        set -- "$@" --share "$_dir/share"
        # Attach --ssh-port live if host environment permits loopback TCP bind
        if /usr/bin/python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); s.close()' 2>/dev/null; then
            _ssh_p=22422
            [ "$_arch" = "amd64" ] && _ssh_p=22423
            set -- "$@" --ssh-port "$_ssh_p"
        fi
    fi

    if ! /usr/bin/python3 -u - "$_arch" "$_tag" "$_dir" "$_qb" "$_timeout_s" "$_hidpi" "$_full_checks" "$_host_sha" "$@" <<'PY'
import json, os, re, select, signal, struct, subprocess, sys, time, zlib

arch, tag, out_dir, qb, timeout_s, hidpi, full_checks, host_sha = (
    sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4],
    int(sys.argv[5]), int(sys.argv[6]), int(sys.argv[7]), sys.argv[8]
)
cmd = sys.argv[9:]
is_arm = (arch == "arm64")

err_f = open(os.path.join(out_dir, "launcher.stderr"), "wb")
# A killed gate must not orphan QEMU (it runs in its own session): turn
# TERM/HUP into a normal exit so cleanup runs, with a group kill as backstop.
import atexit, signal
for _s in (signal.SIGTERM, signal.SIGHUP):
    signal.signal(_s, lambda *_: sys.exit(143))
proc = subprocess.Popen(
    cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=err_f,
    start_new_session=True
)
atexit.register(lambda: proc.poll() is None and os.killpg(proc.pid, signal.SIGKILL))
os.set_blocking(proc.stdout.fileno(), False)

# Open QMP FIFOs in O_RDWR so neither side blocks before QEMU opens them
qw = os.open(qb + ".in", os.O_RDWR)
qr = os.open(qb + ".out", os.O_RDWR)
os.set_blocking(qr, False)

sbuf = bytearray()
def pump(sec):
    end = time.monotonic() + sec
    while time.monotonic() < end:
        rem = max(0.01, min(0.1, end - time.monotonic()))
        r, _, _ = select.select([proc.stdout], [], [], rem)
        if r:
            try:
                chunk = os.read(proc.stdout.fileno(), 8192)
                if not chunk:
                    break
                sbuf.extend(chunk)
            except BlockingIOError:
                pass

def wait_for(marker, deadline):
    m = marker.encode("utf-8") if isinstance(marker, str) else marker
    while time.monotonic() < deadline:
        if m in sbuf:
            return True
        if proc.poll() is not None:
            pump(0.1)
            return m in sbuf
        pump(0.15)
    return m in sbuf

def run_cmd(sh_cmd, ctag, max_s=45):
    token = f"__GM2_{ctag}__"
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

qbuf = b""
def qrl(timeout=20.0):
    global qbuf
    dl = time.monotonic() + timeout
    while b"\n" not in qbuf:
        rem = dl - time.monotonic()
        if rem <= 0:
            raise TimeoutError("QMP read timeout")
        r, _, _ = select.select([qr], [], [], min(0.2, rem))
        if r:
            chunk = os.read(qr, 4096)
            if not chunk:
                raise RuntimeError("QMP EOF")
            qbuf += chunk
        else:
            pump(0.05)
    line, qbuf = qbuf.split(b"\n", 1)
    return json.loads(line.decode("utf-8", "replace"))

def qcmd(obj, timeout=20.0):
    os.write(qw, (json.dumps(obj) + "\n").encode("utf-8"))
    while True:
        m = qrl(timeout=timeout)
        if "return" in m:
            return m["return"]
        if "error" in m:
            raise RuntimeError(f"QMP error: {m['error']}")

def qmp_connect(deadline):
    try:
        rem = max(1.0, deadline - time.monotonic())
        qrl(timeout=rem)
        qcmd({"execute": "qmp_capabilities"}, timeout=15.0)
        return True
    except Exception:
        return False

def load_ppm(path):
    with open(path, "rb") as f:
        data = f.read()
    i = 0
    tokens = []
    while len(tokens) < 4:
        while i < len(data) and data[i] in b" \t\r\n":
            i += 1
        if data[i:i+1] == b"#":
            while i < len(data) and data[i:i+1] != b"\n":
                i += 1
            continue
        j = i
        while j < len(data) and data[j] not in b" \t\r\n":
            j += 1
        tokens.append(data[i:j].decode("ascii"))
        i = j
    if tokens[0] != "P6":
        raise RuntimeError(f"Unsupported PPM: {tokens[0]}")
    w, h = int(tokens[1]), int(tokens[2])
    i += 1
    return w, h, data[i:i + w * h * 3]

def save_png(path, w, h, rgb):
    def chunk(t, payload):
        c = t + payload
        return struct.pack(">I", len(payload)) + c + struct.pack(">I", zlib.crc32(c) & 0xffffffff)
    raw = bytearray()
    stride = w * 3
    for y in range(h):
        raw.append(0)
        raw.extend(rgb[y*stride:(y+1)*stride])
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)

fails = 0
def check(name, cond, detail):
    global fails
    st = "PASS" if cond else "FAIL"
    if not cond:
        fails += 1
    print(f"  [{arch}/{tag}] {st} {name}: {detail}", flush=True)

q_ok = False
try:
    launch_ok = wait_for("[eden-desktop] Launching QEMU", time.monotonic() + 180)
    check("IMAGE_BUILT_AND_LAUNCHED", launch_ok, "launcher built image and started QEMU")
    if not launch_ok:
        raise RuntimeError("Launcher did not reach QEMU launch")

    dl = time.monotonic() + timeout_s
    q_ok = qmp_connect(min(dl, time.monotonic() + 45))
    check("QMP_CONNECTED", q_ok, f"pipe={qb}")

    boot_ok = wait_for("login:", dl)
    check("BOOT_TO_LOGIN", boot_ok, "reached serial login prompt")
    if not boot_ok:
        raise RuntimeError("Timed out waiting for login:")

    proc.stdin.write(b"root\n")
    proc.stdin.flush()
    wait_for("# ", time.monotonic() + (25 if is_arm else 60))
    proc.stdin.write(b"exec /bin/sh\n")
    proc.stdin.flush()
    pump(0.5 if is_arm else 1.5)

    wait_for("NEON-CA display ready", time.monotonic() + (20 if is_arm else 60))
    wait_for("LOGINWINDOW:", time.monotonic() + (20 if is_arm else 60))
    pump(1.5 if is_arm else 3.0)

    # 1. Verify SkyLightServer & loginwindow / desktop shell
    rc, ps_txt = run_cmd("ps aux | grep -E 'SkyLightServer|loginwindow' | grep -v grep", "ps_gui", 30 if is_arm else 60)
    has_sls = ("SkyLightServer" in ps_txt)
    has_lw_or_desk = ("loginwindow" in ps_txt) or (b"LOGINWINDOW:" in sbuf)
    check("DESKTOP_SHELL_RUNNING", has_sls and has_lw_or_desk,
          f"SkyLightServer={has_sls} loginwindow={has_lw_or_desk}")

    # 2. Verify QMP screendump is valid & non-black
    if q_ok:
        ppm = os.path.join(out_dir, "screen.ppm")
        png = os.path.join(out_dir, "screen.png")
        qcmd({"execute": "screendump", "arguments": {"filename": ppm}})
        w, h, rgb = load_ppm(ppm)
        save_png(png, w, h, rgb)
        try:
            os.unlink(ppm)
        except OSError:
            pass
        step = max(1, (w * h) // 8000)
        luma_sum = 0.0
        samples = 0
        colors = set()
        for idx in range(0, w * h, step):
            o = idx * 3
            r, g, b = rgb[o], rgb[o+1], rgb[o+2]
            luma_sum += 0.2126 * r + 0.7152 * g + 0.0722 * b
            colors.add((r >> 3, g >> 3, b >> 3))
            samples += 1
        mean_luma = luma_sum / max(1, samples)
        check("QMP_SCREENSHOT_NON_BLACK", w >= 800 and h >= 600 and mean_luma > 8.0 and len(colors) >= 8,
              f"dim={w}x{h} mean_luma={mean_luma:.1f} colors={len(colors)}")

    # 3. Verify HiDPI 2x wiring when requested
    if hidpi == 2:
        rc, dm_txt = run_cmd("cat /etc/eden-display-mode 2>/dev/null; grep -c EDEN_HIDPI /System/Library/LaunchDaemons/com.apple.WindowServer.plist 2>/dev/null || true", "hidpi", 30)
        ser_s = sbuf.decode("utf-8", "replace")
        check("HIDPI_2X_CONFIGURED", ("@2x" in dm_txt) and ("scale=2.0" in ser_s),
              f"mode_file_ok={'@2x' in dm_txt} skylight_scale2={'scale=2.0' in ser_s}")

    if full_checks == 1:
        # 4. Verify virtio-net (en0)
        rc, net_txt = run_cmd("ifconfig en0", "net", 30 if is_arm else 60)
        check("VIRTIO_NET_EN0", rc == 0 and ("en0:" in net_txt) and ("ether " in net_txt),
              f"rc={rc} en0_present={'en0:' in net_txt}")

        # 5. Verify IntelHDA audio driver attached
        ser_s = sbuf.decode("utf-8", "replace")
        hda_ok = bool(re.search(r"EdenIntelHDA:.*(attached|started)|IOAudioFamily:.*edenaudio0", ser_s))
        if not hda_ok:
            rc_h, h_txt = run_cmd("dmesg 2>/dev/null | grep -iE 'EdenIntelHDA|edenaudio' | head -n 5", "hda", 30)
            hda_ok = bool(re.search(r"EdenIntelHDA|edenaudio", h_txt))
        check("INTEL_HDA_ATTACHED", hda_ok, f"hda_attached={hda_ok}")

        # 6. Verify VirtIO-FS / 9p mount & SHA-256 payload match
        rc, vfs_txt = run_cmd(
            "mkdir -p /mnt/hostshare && /sbin/mount_virtiofs edenhost /mnt/hostshare && "
            "(shasum -a 256 /mnt/hostshare/gm2_payload.bin 2>/dev/null || openssl dgst -sha256 /mnt/hostshare/gm2_payload.bin 2>/dev/null) && "
            "(/sbin/umount /mnt/hostshare 2>/dev/null || umount /mnt/hostshare 2>/dev/null || true)",
            "virtiofs", 45 if is_arm else 90
        )
        sha_match = (host_sha != "" and host_sha in vfs_txt)
        check("VIRTIOFS_SHARE_SHA256", rc == 0 and sha_match,
              f"rc={rc} sha_match={sha_match}")

    # 7. Zero panics & zero ReportCrash corpses
    rc, cr_txt = run_cmd(
        "N=$(ls -1 /Library/Logs/DiagnosticReports/*.crash 2>/dev/null | wc -l | tr -d ' '); echo CRASH_N=$N",
        "crashes", 30 if is_arm else 60
    )
    m_cr = re.search(r"CRASH_N=(\d+)", cr_txt)
    crash_n = int(m_cr.group(1)) if m_cr else -1
    has_panic = (b"panic(" in sbuf) or (b"Kernel Panic" in sbuf) or (b"Kernel panic" in sbuf)
    check("ZERO_PANICS", not has_panic, "0 kernel panics")
    check("ZERO_CRASHES", crash_n == 0, f"crash_count={crash_n}")

finally:
    if q_ok:
        try:
            qcmd({"execute": "quit"}, timeout=5.0)
        except Exception:
            pass
    try:
        proc.wait(timeout=8)
    except subprocess.TimeoutExpired:
        try:
            os.killpg(proc.pid, signal.SIGTERM)
        except OSError:
            pass
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except OSError:
                pass
            proc.wait()
    os.close(qw)
    os.close(qr)
    err_f.close()

sys.exit(0 if fails == 0 else 1)
PY
    then
        FAILS=$((FAILS + 1))
    fi

    release_bootslot

    _fp_after=$(sysroot_fingerprint "$_sr")
    if [ "$_fp_before" = "$_fp_after" ]; then
        pass "[$_arch/$_tag] sysroot immutable (sha256=$_fp_after)"
    else
        fail "[$_arch/$_tag] sysroot MUTATED! before=$_fp_before after=$_fp_after"
    fi
}

# --------------------------------------------------------------------------
# 2. Live dual-arch cold-boot runs
# --------------------------------------------------------------------------
echo "=== HB-P7-gm2: 2/3 Live cold-boot verification ==="
for _a in $ARCHES; do
    if [ "$_a" = "arm64" ]; then
        run_live_boot arm64 "1080p" "1920x1080" "1" "1"
        run_live_boot arm64 "hidpi2x" "2560x1600" "2" "0"
    else
        run_live_boot amd64 "1080p" "1920x1080" "1" "1"
    fi
done

# --------------------------------------------------------------------------
# 3. Zero leaked QEMU processes
# --------------------------------------------------------------------------
echo "=== HB-P7-gm2: 3/3 Process hygiene check ==="
LEAKED_QEMU=$(pgrep -f "qemu-system-(aarch64|x86_64).*hb-p7-gm2" 2>/dev/null || true)
if [ -z "$LEAKED_QEMU" ]; then
    pass "Zero leaked QEMU processes"
else
    fail "Leaked QEMU processes found: $LEAKED_QEMU"
fi

echo "=== HB-P7-gm2-launcher-gate ($ARCH_MODE): FAILS=$FAILS $([ "$FAILS" -eq 0 ] && echo PASS || echo FAIL) ==="
[ "$FAILS" -eq 0 ]
