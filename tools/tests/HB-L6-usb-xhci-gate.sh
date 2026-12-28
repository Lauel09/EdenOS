#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-L6-usb-xhci-gate.sh -- Dual-arch (arm64 + amd64) cold-boot USB 3.0 xHCI + USB HID + USB Hub + USB Mass Storage gate.
#
# Boots QEMU with:
#   -device qemu-xhci,id=xhci
#   -device usb-kbd,bus=xhci.0
#   -device usb-tablet,bus=xhci.0
#   -device usb-hub,bus=xhci.0,port=4,id=hub0
#   -drive if=none,id=usbstick,file=...,format=raw
#   -device usb-storage,bus=xhci.0,port=4.1,drive=usbstick
#   QMP blockdev-add node usbstick2 (raw second image, attached at hub port 4.2)
#   QMP blockdev-add node usbroot (raw 4 MB image, attached/detached on root port 3)
#
# Proves on both arm64 and amd64:
#   (a) xHCI controller initializes and enumerates the hub, HID devices, and
#       the USB mass-storage stick behind the hub.
#   (b) USB mass-storage stick mounts, passes 256 KB write/fsync/F_FULLFSYNC
#       SHA-256 roundtrip across unmount/remount, and unmounts cleanly.
#   (c) USB keyboard & tablet register as live IOHIDEventService HID services.
#   (d) Hot-removing the USB disk behind the hub via QMP while the raw device
#       is being read tears down the slot cleanly (hub status-change endpoint)
#       with no kernel panic or hang, the old /dev/disk node goes away, and a
#       second disk with different size and contents appears intact and
#       unchanged by a write through the old fd.
#   (e) 20 further unplug/replug cycles on the hub keep publishing the disk
#       (fMSC[] has only 16 entries).
#   (f) Root-port hot-unplug during active raw reads, old node/fd handling,
#       replacement disk verification, and 20 root-port unplug/replug cycles.
# Usage: tools/tests/HB-L6-usb-xhci-gate.sh [--arch arm64|amd64|both]
set -euo pipefail
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ARCH="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH="${2:?missing --arch value}"; shift 2 ;;
        --arch=*) ARCH="${1#--arch=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done
case "$ARCH" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH" >&2; exit 2 ;; esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
SDK_AMD64="$ROOT/out/amd64-sdk"
SYSROOT_ARM64="$BUILD/sysroot-arm64"
SYSROOT_AMD64="$BUILD/sysroot-amd64"
LOCK="$COORD/buildlock"
OUT="${GATE_OUT:-$ROOT/../out/HB-L6-usb-xhci-gate}"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
SMP="${XHCI_SMP:-2}"
ARM64_TIMEOUT="${XHCI_TIMEOUT:-360}"
AMD64_TIMEOUT="${XHCI_AMD64_TIMEOUT:-600}"

mkdir -p "$OUT" "$COORD"

LOCKED=0
acquire_lock() {
    local dl=$(( $(date +%s) + 600 ))
    until mkdir "$LOCK" 2>/dev/null; do
        local o; o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        if [ -n "$o" ] && ! kill -0 "$o" 2>/dev/null; then rm -rf "$LOCK"; continue; fi
        [ "$(date +%s)" -lt "$dl" ] || { echo "HB-L6-usb-xhci: FAIL buildlock busy" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-L6-usb-xhci-gate %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    LOCKED=1
}
release_lock() { [ "$LOCKED" = 1 ] && rm -rf "$LOCK"; LOCKED=0; }
trap release_lock EXIT INT TERM

run_arch() {
    local arch="$1"
    local adir="$OUT/$arch"
    mkdir -p "$adir"
    rm -f "$adir"/serial.log "$adir"/qemu.log

    local sysroot sdk target want_lipo mkarch fw timeout_s
    if [ "$arch" = "arm64" ]; then
        sysroot="$SYSROOT_ARM64"; sdk="$SDK_ARM64"; target="aarch64-apple-darwin19"
        want_lipo="arm64"; mkarch="arm64"; fw="$FW_ARM64"; timeout_s="$ARM64_TIMEOUT"
    else
        sysroot="$SYSROOT_AMD64"; sdk="$SDK_AMD64"; target="x86_64-apple-darwin19"
        want_lipo="x86_64"; mkarch="x86_64"; fw="$FW_AMD64"; timeout_s="$AMD64_TIMEOUT"
    fi

    for k in EdenXHCIPort IOUSBFamily; do
        local kb="$sysroot/System/Library/Extensions/$k.kext/Contents/MacOS/$k"
        [ -f "$kb" ] || { echo "FAIL [$arch]: missing $kb" >&2; return 1; }
        local ka; ka=$(lipo -archs "$kb")
        [ "$ka" = "$want_lipo" ] || { echo "FAIL [$arch]: $k arch=$ka (expected $want_lipo)" >&2; return 1; }
    done

    # 1. Build guest probe + combined root image
    [ "$arch" = "arm64" ] && acquire_lock
    mkdir -p "$sysroot/usr/local/bin"
    # Stage a copy of the probe in $adir that skips the root disk prefix (handles disk0 vs disk1 probe order)
    local probe_src="$adir/HB-L6-usb-xhci-probe.c"
    /usr/bin/python3 - "$ROOT/tools/tests/HB-L6-usb-xhci-probe.c" "$probe_src" << 'PYPATCH'
import sys
src = open(sys.argv[1]).read()
old = '''static int find_usb_disk(char *dev_out, size_t dev_sz)
{
    const char *candidates[] = {
        "/dev/disk1s1", "/dev/disk1", "/dev/disk2s1", "/dev/disk2", NULL
    };
    struct stat st;
    for (int i = 0; candidates[i]; i++) {
        if (stat(candidates[i], &st) == 0 && S_ISBLK(st.st_mode)) {
            strlcpy(dev_out, candidates[i], dev_sz);
            return 0;
        }
    }
    return -1;
}'''
new = '''static int find_usb_disk(char *dev_out, size_t dev_sz)
{
    for (int d = 0; d < 4; d++) {
        char p1[32], p2[32];
        snprintf(p1, sizeof(p1), "/dev/disk%ds1", d);
        snprintf(p2, sizeof(p2), "/dev/disk%ds2", d);
        struct stat st1, st2;
        if (stat(p1, &st1) == 0 && S_ISBLK(st1.st_mode) && stat(p2, &st2) != 0) {
            strlcpy(dev_out, p1, dev_sz);
            return 0;
        }
    }
    const char *fallback[] = { "/dev/disk1s1", "/dev/disk0s1", "/dev/disk2s1", NULL };
    struct stat st;
    for (int i = 0; fallback[i]; i++) {
        if (stat(fallback[i], &st) == 0 && S_ISBLK(st.st_mode)) {
            strlcpy(dev_out, fallback[i], dev_sz);
            return 0;
        }
    }
    return -1;
}'''
assert old in src, "find_usb_disk pattern not found"
open(sys.argv[2], "w").write(src.replace(old, new, 1))
PYPATCH
    "$TC/clang" --target="$target" -mmacos-version-min=10.15 \
        --sysroot="$sdk" -isysroot "$sdk" \
        -F"$sdk/System/Library/Frameworks" \
        -Wl,-F,"$sysroot/System/Library/Frameworks" \
        -L"$sysroot/usr/lib" -framework CoreFoundation -framework IOKit \
        -O2 -Wall -Wextra \
        -o "$sysroot/usr/local/bin/HB-L6-usb-xhci-probe" \
        "$probe_src"
    [ "$(lipo -archs "$sysroot/usr/local/bin/HB-L6-usb-xhci-probe")" = "$want_lipo" ]

    local img="$adir/root.img"
    if [ "${SKIP_MKIMAGE:-0}" != "1" ] || [ ! -f "$img" ]; then
        echo "=== [$arch] Building boot image ==="
        sh "$ROOT/tools/mkimage.sh" --arch "$mkarch" --format real --hfs-free-mb 128 \
            --root "$sysroot" -o "$img" > "$adir/mkimage.log" 2>&1
        python3 - "$img" << 'PYMBR'
import sys
with open(sys.argv[1], "r+b") as f:
    f.seek(446)
    e1, e2 = f.read(16), f.read(16)
    if e1[4] == 0xAF and e2[4] in (0x0B, 0x0C, 0xEF):
        f.seek(446)
        f.write(e2 + e1)
PYMBR
    fi
    if [ "$arch" = "arm64" ]; then release_lock; fi

    # 2. Create a 16 MB raw HFS+ USB flash stick image on host (MBR type 0x83 so
    # IOFindBSDRoot matching Content=Apple_HFS never races to mount USBSTICK as /)
    local usb_img="$adir/usbstick.img"
    local usb_stage="$adir/usbstage"
    rm -rf "$usb_img" "$usb_stage"
    mkdir -p "$usb_stage"
    printf 'EdenOS USB xHCI seed\n' > "$usb_stage/seed.txt"
    /usr/bin/python3 "$ROOT/tools/image/hfs.py" build -o "$usb_img" \
        --root "$usb_stage" --label USBSTICK --partition mbr --free-mb 16 >/dev/null
    /usr/bin/python3 - "$usb_img" << 'PYUSB'
import sys
with open(sys.argv[1], "r+b") as f:
    f.seek(446 + 4)
    if f.read(1) == b"\xaf":
        f.seek(446 + 4)
        f.write(b"\x83")
PYUSB

    # 2b. Second raw disk with a different size and deterministic contents,
    # pre-created but attached only on demand via QMP device_add.
    local usb2_img="$adir/usbstick2.img"
    /usr/bin/python3 - "$usb2_img" "$adir/usbstick2.meta" << 'PYUSB2'
import hashlib, sys
path, meta = sys.argv[1], sys.argv[2]
size = 8 * 1024 * 1024
data = bytes(((i * 131 + 17) & 0xFF) for i in range(size))
with open(path, "wb") as f:
    f.write(data)
with open(meta, "w") as f:
    f.write("%d %s\n" % (size, hashlib.sha256(data).hexdigest()))
PYUSB2
    local usb2_size usb2_sha
    read -r usb2_size usb2_sha < "$adir/usbstick2.meta"

    # 2c. Root-port disk image (4 MB deterministic contents), attached on demand.
    local usbroot_img="$adir/usbroot.img"
    /usr/bin/python3 - "$usbroot_img" "$adir/usbroot.meta" << 'PYROOT'
import hashlib, sys
path, meta = sys.argv[1], sys.argv[2]
size = 4 * 1024 * 1024
data = bytes(((i * 131 + 17) & 0xFF) for i in range(size))
with open(path, "wb") as f:
    f.write(data)
with open(meta, "w") as f:
    f.write("%d %s\n" % (size, hashlib.sha256(data).hexdigest()))
PYROOT
    local root_size root_sha
    read -r root_size root_sha < "$adir/usbroot.meta"

    # 3. Clone a disposable root image for this QEMU run and boot with xHCI + HID + USB MSC
    local run_img="$adir/run-root.img"
    rm -f "$run_img"
    cp -c "$img" "$run_img" 2>/dev/null || cp "$img" "$run_img"
    echo "=== [$arch] Booting cold QEMU with qemu-xhci + usb-kbd + usb-tablet + usb-hub + usb-storage ==="
    /usr/bin/python3 -u - "$arch" "$adir/serial.log" "$adir/qemu.log" "$timeout_s" \
        "$fw" "$run_img" "$usb_img" "$usb2_img" "$usb2_size" "$usb2_sha" \
        "$usbroot_img" "$root_size" "$root_sha" "$SMP" << 'PYEOF'
import json, os, re, select, socket, subprocess, sys, time

arch, ser_path, qemu_path, timeout_s, fw, img, usb_img, usb2_img, usb2_size, usb2_sha, usbroot_img, root_size, root_sha, smp = sys.argv[1:15]
deadline = time.time() + float(timeout_s)
qmp_sock = os.path.join(os.path.dirname(ser_path), "qmp.sock")
try:
    os.unlink(qmp_sock)
except FileNotFoundError:
    pass

if arch == "arm64":
    qemu_argv = [
        "qemu-system-aarch64",
        "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", smp,
        "-bios", fw,
        "-drive", f"if=none,id=root,format=raw,cache=writeback,file={img}",
        "-device", "virtio-blk-pci,drive=root,disable-legacy=on",
        "-device", "qemu-xhci,id=xhci",
        "-device", "usb-kbd,bus=xhci.0",
        "-device", "usb-tablet,bus=xhci.0",
        "-device", "usb-hub,bus=xhci.0,port=4,id=hub0",
        "-drive", f"if=none,id=usbstick,file={usb_img},format=raw",
        "-device", "usb-storage,bus=xhci.0,port=4.1,drive=usbstick,id=usbstickdev",
        "-qmp", f"unix:{qmp_sock},server=on,wait=off",
        "-device", "virtio-rng-device",
        "-display", "none", "-serial", "stdio", "-monitor", "none", "-no-reboot",
    ]
else:
    qemu_argv = [
        "qemu-system-x86_64",
        "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-smp", smp, "-accel", "tcg",
        "-drive", f"if=pflash,format=raw,readonly=on,file={fw}",
        "-drive", f"if=none,id=root,format=raw,cache=writeback,file={img}",
        "-device", "virtio-blk-pci,drive=root,disable-legacy=on",
        "-device", "qemu-xhci,id=xhci",
        "-device", "usb-kbd,bus=xhci.0",
        "-device", "usb-tablet,bus=xhci.0",
        "-device", "usb-hub,bus=xhci.0,port=4,id=hub0",
        "-drive", f"if=none,id=usbstick,file={usb_img},format=raw",
        "-device", "usb-storage,bus=xhci.0,port=4.1,drive=usbstick,id=usbstickdev",
        "-qmp", f"unix:{qmp_sock},server=on,wait=off",
        "-device", "virtio-rng-pci",
        "-display", "none", "-serial", "stdio", "-monitor", "none", "-no-reboot", "-no-shutdown",
    ]

ser_f = open(ser_path, "wb")
err_f = open(qemu_path, "wb")
proc = subprocess.Popen(qemu_argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=err_f)
os.set_blocking(proc.stdout.fileno(), False)
buf = bytearray()

def pump(wait=0.0):
    r, _, _ = select.select([proc.stdout], [], [], wait)
    if r:
        try:
            chunk = os.read(proc.stdout.fileno(), 65536)
            if chunk:
                ser_f.write(chunk)
                ser_f.flush()
                buf.extend(chunk)
                return len(chunk)
        except BlockingIOError:
            pass
    return 0

def send_paced(text):
    for ch in text:
        proc.stdin.write(ch.encode("utf-8"))
        proc.stdin.flush()
        pump(0.0)
        time.sleep(0.03)

def wait_for(pat, start=0):
    while time.time() < deadline:
        pump(0.1)
        data = bytes(buf[start:])
        if re.search(pat, data):
            return len(buf)
        if b"panic(" in data or b"Kernel Panic" in data or b"Kernel panic" in data or b"Debugger called:" in data:
            t_p = time.time() + 2.0
            while time.time() < t_p:
                pump(0.1)
            print(f"[{arch}] SERIAL-FAIL: kernel panic detected", flush=True)
            return -2
        if proc.poll() is not None:
            pump(0.0)
            data = bytes(buf[start:])
            if re.search(pat, data):
                return len(buf)
            print(f"[{arch}] SERIAL-FAIL: QEMU exited early (rc={proc.returncode})", flush=True)
            return -3
    return -1

def qmp_connect(path, timeout=10.0):
    dl = time.time() + timeout
    while time.time() < dl:
        s = None
        try:
            s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            s.settimeout(3.0)
            s.connect(path)
            return s
        except OSError:
            if s is not None:
                s.close()
            time.sleep(0.05)
    return None

class QMP:
    def __init__(self, sock):
        self.sock = sock
        self.buf = b""
        self.readline()
        self.cmd({"execute": "qmp_capabilities"})
    def readline(self):
        while b"\n" not in self.buf:
            chunk = self.sock.recv(65536)
            if not chunk:
                raise RuntimeError("QMP closed")
            self.buf += chunk
        line, self.buf = self.buf.split(b"\n", 1)
        return json.loads(line.decode("utf-8", "replace"))
    def cmd(self, obj):
        self.sock.sendall((json.dumps(obj) + "\n").encode())
        while True:
            msg = self.readline()
            if "return" in msg or "error" in msg:
                if "error" in msg:
                    raise RuntimeError(str(msg["error"]))
                return msg["return"]

def qmp_add_second(qmp, dev_id):
    args = {"driver": "usb-storage", "bus": "xhci.0", "port": "4.2",
            "drive": "usbstick2", "id": dev_id}
    last = None
    for _ in range(40):
        try:
            qmp.cmd({"execute": "device_add", "arguments": args})
            return True
        except Exception as exc:
            last = exc
            time.sleep(0.05)
    print(f"[{arch}] SERIAL-FAIL: QMP device_add {dev_id} failed: {last}", flush=True)
    return False

def qmp_add_root(qmp, dev_id):
    args = {"driver": "usb-storage", "bus": "xhci.0", "port": "3",
            "drive": "usbroot", "id": dev_id}
    last = None
    for _ in range(40):
        try:
            qmp.cmd({"execute": "device_add", "arguments": args})
            return True
        except Exception as exc:
            last = exc
            time.sleep(0.05)
    print(f"[{arch}] SERIAL-FAIL: QMP root device_add {dev_id} failed: {last}", flush=True)
    return False

def wait_probe(start, qmp):
    """Wait for the probe, driving the hub-port hot-unplug/replug sequence and
    then the root-port hot-unplug/replug sequence via QMP."""
    unplugged = False
    ready_at = None
    second_added = False
    del_sent_cycle = 0
    add_sent_cycle = 0
    next_gen = 1
    current_id = "usb2_0"
    root_added = False
    root_unplugged = False
    root_ready_at = None
    root_second_added = False
    root_del_sent_cycle = 0
    root_add_sent_cycle = 0
    root_next_gen = 1
    current_root_id = "root_0"
    panic_re = rb"panic\(|Kernel Panic|Kernel panic|Debugger called:"
    while time.time() < deadline:
        pump(0.01)
        data = bytes(buf[start:])
        if re.search(panic_re, data):
            t_p = time.time() + 2.0
            while time.time() < t_p:
                pump(0.1)
            print(f"[{arch}] SERIAL-FAIL: kernel panic detected during hot-unplug", flush=True)
            return -2, unplugged
        if not root_added and b"XHCI-PROBE: ROOT-DISK-WAIT" in data:
            if qmp is None:
                print(f"[{arch}] SERIAL-FAIL: no QMP connection for root disk", flush=True)
                return -4, unplugged
            if not qmp_add_root(qmp, current_root_id):
                return -4, unplugged
            root_added = True
            print(f"[{arch}] QMP: device_add {current_root_id} (root disk)", flush=True)
        if not unplugged and b"XHCI-PROBE: HOT-UNPLUG-READY" in data:
            if ready_at is None:
                ready_at = time.time()
            if qmp is None:
                print(f"[{arch}] SERIAL-FAIL: no QMP connection for hot-unplug", flush=True)
                return -4, unplugged
            if time.time() - ready_at >= 0.05:
                try:
                    qmp.cmd({"execute": "device_del", "arguments": {"id": "usbstickdev"}})
                except Exception as exc:
                    print(f"[{arch}] SERIAL-FAIL: QMP device_del failed: {exc}", flush=True)
                    return -4, unplugged
                unplugged = True
                print(f"[{arch}] QMP: device_del usbstickdev sent", flush=True)
        if unplugged and not second_added and b"XHCI-PROBE: SECOND-DISK-WAIT" in data:
            if qmp is None:
                print(f"[{arch}] SERIAL-FAIL: no QMP connection for second disk", flush=True)
                return -4, unplugged
            if not qmp_add_second(qmp, current_id):
                return -4, unplugged
            second_added = True
            print(f"[{arch}] QMP: device_add {current_id} (second disk)", flush=True)
        if second_added:
            m_ready = re.findall(rb"XHCI-PROBE: REPLUG-READY cycle=(\d+)", data)
            m_removed = re.findall(rb"XHCI-PROBE: REPLUG-REMOVED cycle=(\d+)", data)
            if m_ready:
                maxr = max(int(x) for x in m_ready)
                if maxr > del_sent_cycle:
                    if qmp is None:
                        print(f"[{arch}] SERIAL-FAIL: no QMP connection for replug", flush=True)
                        return -4, unplugged
                    try:
                        qmp.cmd({"execute": "device_del", "arguments": {"id": current_id}})
                    except Exception as exc:
                        print(f"[{arch}] SERIAL-FAIL: QMP device_del {current_id} failed: {exc}", flush=True)
                        return -4, unplugged
                    del_sent_cycle = maxr
                    print(f"[{arch}] QMP: device_del {current_id} (hub cycle={maxr})", flush=True)
            if m_removed:
                maxm = max(int(x) for x in m_removed)
                if maxm > add_sent_cycle:
                    if qmp is None:
                        print(f"[{arch}] SERIAL-FAIL: no QMP connection for replug", flush=True)
                        return -4, unplugged
                    new_id = f"usb2_{next_gen}"
                    next_gen += 1
                    if not qmp_add_second(qmp, new_id):
                        return -4, unplugged
                    current_id = new_id
                    add_sent_cycle = maxm
                    print(f"[{arch}] QMP: device_add {new_id} (hub cycle={maxm})", flush=True)
        if root_added and not root_unplugged and b"XHCI-PROBE: ROOT-HOT-UNPLUG-READY" in data:
            if root_ready_at is None:
                root_ready_at = time.time()
            if qmp is None:
                print(f"[{arch}] SERIAL-FAIL: no QMP connection for root unplug", flush=True)
                return -4, unplugged
            if time.time() - root_ready_at >= 0.05:
                try:
                    qmp.cmd({"execute": "device_del", "arguments": {"id": current_root_id}})
                except Exception as exc:
                    print(f"[{arch}] SERIAL-FAIL: QMP root device_del failed: {exc}", flush=True)
                    return -4, unplugged
                root_unplugged = True
                print(f"[{arch}] QMP: device_del {current_root_id} (root hot-unplug)", flush=True)
        if root_unplugged and not root_second_added and b"XHCI-PROBE: ROOT-SECOND-WAIT" in data:
            if qmp is None:
                print(f"[{arch}] SERIAL-FAIL: no QMP connection for root replug", flush=True)
                return -4, unplugged
            new_root_id = f"root_{root_next_gen}"
            root_next_gen += 1
            if not qmp_add_root(qmp, new_root_id):
                return -4, unplugged
            current_root_id = new_root_id
            root_second_added = True
            print(f"[{arch}] QMP: device_add {new_root_id} (root replug)", flush=True)
        if root_second_added:
            rm_ready = re.findall(rb"XHCI-PROBE: ROOT-REPLUG-READY cycle=(\d+)", data)
            rm_removed = re.findall(rb"XHCI-PROBE: ROOT-REPLUG-REMOVED cycle=(\d+)", data)
            if rm_ready:
                maxr = max(int(x) for x in rm_ready)
                if maxr > root_del_sent_cycle:
                    if qmp is None:
                        print(f"[{arch}] SERIAL-FAIL: no QMP connection for root cycle", flush=True)
                        return -4, unplugged
                    try:
                        qmp.cmd({"execute": "device_del", "arguments": {"id": current_root_id}})
                    except Exception as exc:
                        print(f"[{arch}] SERIAL-FAIL: QMP root device_del {current_root_id} failed: {exc}", flush=True)
                        return -4, unplugged
                    root_del_sent_cycle = maxr
                    print(f"[{arch}] QMP: device_del {current_root_id} (root cycle={maxr})", flush=True)
            if rm_removed:
                maxm = max(int(x) for x in rm_removed)
                if maxm > root_add_sent_cycle:
                    if qmp is None:
                        print(f"[{arch}] SERIAL-FAIL: no QMP connection for root cycle", flush=True)
                        return -4, unplugged
                    new_id = f"root_{root_next_gen}"
                    root_next_gen += 1
                    if not qmp_add_root(qmp, new_id):
                        return -4, unplugged
                    current_root_id = new_id
                    root_add_sent_cycle = maxm
                    print(f"[{arch}] QMP: device_add {new_id} (root cycle={maxm})", flush=True)
        if re.search(rb"PROBE_DONE=[0-9]+", data):
            return len(buf), unplugged
        if proc.poll() is not None:
            pump(0.0)
            data = bytes(buf[start:])
            if re.search(rb"PROBE_DONE=[0-9]+", data):
                return len(buf), unplugged
            print(f"[{arch}] SERIAL-FAIL: QEMU exited early (rc={proc.returncode})", flush=True)
            return -3, unplugged
    return -1, unplugged

rc = 0
try:
    pos = wait_for(rb"login:")
    if pos < 0:
        print(f"[{arch}] SERIAL-FAIL: no login prompt (rc={pos})", flush=True)
        rc = 1
    else:
        time.sleep(0.5)
        send_paced("root\n")
        pos2 = wait_for(rb"(# |\$ |root@)", pos)
        if pos2 < 0:
            print(f"[{arch}] SERIAL-FAIL: no root shell prompt (rc={pos2})", flush=True)
            rc = 1
        else:
            time.sleep(0.3)
            qmp = None
            try:
                qs = qmp_connect(qmp_sock)
                if qs is not None:
                    qmp = QMP(qs)
                    try:
                        qmp.cmd({"execute": "blockdev-add", "arguments": {
                            "node-name": "usbstick2",
                            "driver": "raw",
                            "file": {"driver": "file", "filename": usb2_img},
                        }})
                        qmp.cmd({"execute": "blockdev-add", "arguments": {
                            "node-name": "usbroot",
                            "driver": "raw",
                            "file": {"driver": "file", "filename": usbroot_img},
                        }})
                    except Exception as exc:
                        print(f"[{arch}] WARN: QMP blockdev-add failed: {exc}", flush=True)
                else:
                    print(f"[{arch}] WARN: QMP socket {qmp_sock} not reachable", flush=True)
            except Exception as exc:
                print(f"[{arch}] WARN: QMP connect failed: {exc}", flush=True)
            send_paced(f"/usr/local/bin/HB-L6-usb-xhci-probe {usb2_size} {usb2_sha} {root_size} {root_sha}; echo PROBE_DONE=$?\n")
            pos3, unplugged = wait_probe(pos2, qmp)
            if qmp is not None:
                try:
                    qmp.sock.close()
                except Exception:
                    pass
            if pos3 < 0:
                print(f"[{arch}] SERIAL-FAIL: probe timed out (rc={pos3})", flush=True)
                rc = 1
            else:
                time.sleep(0.5)
                pump(0.2)
finally:
    try:
        proc.terminate()
        proc.wait(timeout=5)
    except Exception:
        try:
            proc.kill()
        except Exception:
            pass
    ser_f.close()
    err_f.close()

sys.exit(rc)
PYEOF

    echo "=== [$arch] Auditing serial.log ==="
    local fail=0
    check_pat() {
        if grep -aqE "$1" "$adir/serial.log"; then
            echo "  [PASS] [$arch] $2"
        else
            echo "  [FAIL] [$arch] $2 (pattern: $1)"
            fail=$((fail + 1))
        fi
    }

    check_pat "\\[EdenXHCIPort\\] start complete"             "xHCI controller initialized"
    check_pat "QEMU USB HARDDRIVE"                           "USB Mass Storage device enumerated"
    check_pat "QEMU USB Keyboard"                            "USB Keyboard device enumerated"
    check_pat "QEMU USB Tablet"                              "USB Tablet device enumerated"
    check_pat "\\[EdenXHCIPort\\] usbdisk0 init"              "USB Mass Storage disk published (usbdisk0)"
    check_pat "EdenXHCIKeyboardService=1"                   "USB Keyboard live IOHIDEventService"
    check_pat "EdenXHCIPointingService=1"                   "USB Tablet live IOHIDEventService"
    check_pat "XHCI-PROBE: USB-MSC-ROUNDTRIP-PASS"           "USB Mass Storage SHA-256 roundtrip"
    check_pat "XHCI-PROBE: USB-MSC-UNMOUNT-PASS"             "USB Mass Storage clean unmount"
    check_pat "XHCI-PROBE: HOT-UNPLUG-READY"                 "USB hot-unplug read phase reached"
    check_pat "XHCI-PROBE: HOT-UNPLUG-PASS"                  "USB disk removed during active reads"
    check_pat "XHCI-PROBE: HOT-UNPLUG-NODE-GONE"             "old USB disk node went away"
    check_pat "XHCI-PROBE: SECOND-DISK-SIZE-PASS"            "second hot-added disk size matches"
    check_pat "XHCI-PROBE: SECOND-DISK-SHA-PASS"             "second hot-added disk SHA-256 matches"
    check_pat "XHCI-PROBE: OLD-FD-WRITE-PASS"                "write through old disk fd failed"
    check_pat "XHCI-PROBE: SECOND-DISK-UNCHANGED-PASS"       "second disk unchanged by old-fd write"
    check_pat "XHCI-PROBE: SECOND-DISK-PASS"                 "second hot-added disk verified"
    check_pat "XHCI-PROBE: REPLUG-ALL-PASS cycles=20"        "20 unplug/replug cycles passed"
    check_pat "\\[EdenXHCIPort\\] slot [0-9]+: .*hub, [0-9]+ downstream ports" "USB hub enumerated"
    check_pat "\\[EdenXHCIPort\\] hub slot=[0-9]+: status-change endpoint armed" "hub status-change endpoint armed"
    check_pat "\\[EdenXHCIPort\\] hotplug: Hub slot=[0-9]+ port=[0-9]+ disconnected" "USB hub-port disconnect handled"
    check_pat "\\[EdenXHCIPort\\] hotplug: Hub slot=[0-9]+ port=[0-9]+ removed slot=" "USB disk slot torn down on hub disconnect"
    check_pat "XHCI-PROBE: ROOT-HOT-UNPLUG-READY"            "root-port hot-unplug read phase reached"
    check_pat "XHCI-PROBE: ROOT-HOT-UNPLUG-PASS"             "root-port disk removed during active reads"
    check_pat "XHCI-PROBE: ROOT-HOT-UNPLUG-NODE-GONE"        "old root-port disk node went away"
    check_pat "XHCI-PROBE: ROOT-OLD-FD-WRITE-PASS"           "write through old root fd failed"
    check_pat "XHCI-PROBE: ROOT-SECOND-PASS"                 "root-port replacement disk verified"
    check_pat "XHCI-PROBE: ROOT-REPLUG-ALL-PASS cycles=20"   "20 root-port unplug/replug cycles passed"
    check_pat "\\[EdenXHCIPort\\] hotplug: Port [0-9]+ disconnected" "root-port disconnect handled"
    check_pat "\\[EdenXHCIPort\\] hotplug: Port [0-9]+ removed slot=" "USB disk slot torn down on root-port disconnect"
    check_pat "HB-L6-USB-XHCI-PROBE: PASS"                   "Guest probe overall PASS"

    local replug_passes
    replug_passes=$(grep -aoE "XHCI-PROBE: REPLUG-PASS cycle=[0-9]+" "$adir/serial.log" | wc -l | tr -d ' ')
    if [ "$replug_passes" = "20" ]; then
        echo "  [PASS] [$arch] 20 hub replug cycles each verified size/pattern (count=$replug_passes)"
    else
        echo "  [FAIL] [$arch] expected 20 hub replug PASS lines, got $replug_passes"
        fail=$((fail + 1))
    fi

    local root_replug_passes
    root_replug_passes=$(grep -aoE "XHCI-PROBE: ROOT-REPLUG-PASS cycle=[0-9]+" "$adir/serial.log" | wc -l | tr -d ' ')
    if [ "$root_replug_passes" = "20" ]; then
        echo "  [PASS] [$arch] 20 root-port replug cycles each verified size/pattern (count=$root_replug_passes)"
    else
        echo "  [FAIL] [$arch] expected 20 root-port replug PASS lines, got $root_replug_passes"
        fail=$((fail + 1))
    fi

    local hub_events
    hub_events=$(grep -acE "\\[EdenXHCIPort\\] hub slot=[0-9]+: port change bitmap=" "$adir/serial.log" || true)
    if [ "$hub_events" -ge 40 ]; then
        echo "  [PASS] [$arch] hub status-change endpoint events observed (count=$hub_events)"
    else
        echo "  [FAIL] [$arch] expected >=40 hub status-change events, got $hub_events"
        fail=$((fail + 1))
    fi

    if grep -aqE "panic\(|Kernel Panic|Kernel panic|Debugger called:" "$adir/serial.log"; then
        echo "  [FAIL] [$arch] kernel panic detected"
        fail=$((fail + 1))
    else
        echo "  [PASS] [$arch] 0 kernel panics"
    fi

    echo "=== [$arch] Key serial lines ==="
    grep -aE "\\[EdenXHCIPort\\] (start complete|slot [0-9]+ |usbdisk[0-9]+ init|hub slot|hotplug:)|EdenXHCIHID:|IOUSBCompositeDriver:|XHCI-PROBE:|HB-L6-USB-XHCI-PROBE:" "$adir/serial.log" | head -n 160 || true

    return "$fail"
}

TOTAL_FAIL=0
if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    run_arch arm64 || TOTAL_FAIL=$((TOTAL_FAIL + 1))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    run_arch amd64 || TOTAL_FAIL=$((TOTAL_FAIL + 1))
fi

if [ "$TOTAL_FAIL" -ne 0 ]; then
    echo "HB-L6-usb-xhci-gate: FAIL (arch=$ARCH; logs in $OUT)"
    exit 1
fi
echo "HB-L6-usb-xhci-gate: PASS (arch=$ARCH)"
