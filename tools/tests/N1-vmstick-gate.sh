#!/bin/sh
# N1 gate (ROADMAP step 1): the bare-metal USB-stick boot, emulated in QEMU.
# The loader black box (D3) must work on the real stick artifact with no
# UART at all, and the boot must get past the loader to the login GUI.
#
#   1. Build the exact stick image a laptop gets: mkimage.sh --format real
#      (MBR disk: 0xAF Apple_HFS root + 0x0B FAT16 ESP), under the build lock.
#   2. Boot that one image as a USB mass-storage device on qemu-xhci
#      (q35 + OVMF, 2 GiB, -smp 4, Skylake-Client), -display none and
#      -serial none -- no console of any kind, like a real laptop.
#      A late QMP screendump is the only picture of the result.
#   3. After QEMU stops, read \ravyn\loader.log back from the ESP partition
#      with mtools and check every expected loader line individually
#      (tools/tests/N1-vmstick.host.txt; formats are the loader_log calls in
#      tools/bootloader/uefi_stub.c).  No ERROR/FATAL line may be present,
#      and the kernel command line must carry neither serial=3 (no UART)
#      nor rd=md0 (the real profile roots on the HFS partition, not a
#      RAM disk).
#   4. The framebuffer must be the 1280x800 GUI the loader published via
#      GOP (loader.log geometry), not OVMF's 640x480 banner, and must NOT
#      be XNU's root-wait screen: that frame is >99% exact #bfbfbf grey
#      (measured 99.56% on the known root-wait screendump, logo + "Still
#      waiting for root device" text at the bottom).
#   5. Decisive positive signal (a live frame alone is not proof): the
#      guest must have mounted the HFS root rw and run userland, which
#      creates files that are never staged into the image —
#      /private/var/run/.systemStarterRunning, /private/var/run/utmpx and
#      /private/var/db/launchd.db/com.apple.launchd/overrides.plist.
#      The gate records their absence before the boot, then reads the
#      HFS slice back with tools/image/hfs.py after QEMU stops and
#      requires all three.  (QEMU is SIGTERMed, so the volume is left
#      dirty: the read-back copy has its alternate volume header synced
#      from the primary and the unmounted mask restored before verify;
#      the guest's catalog entries are what is being checked.)
#
# Usage: tools/tests/N1-vmstick-gate.sh [--out-prefix out/N1-vmstick]
# Env:   N1_BOOT_SECS  seconds to let the guest run before the screendump
#                      (default 150); N1_SYSROOT (default ../build/sysroot).
# Prints "N1-vmstick PASS" or "N1-vmstick FAIL: <specific reason>"; exit 0/1.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT"
P=out/N1-vmstick
[ "${1:-}" = --out-prefix ] && P=$2
fail() { echo "N1-vmstick FAIL: $*"; exit 1; }

COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord ||
    fail "tools/find-rt.sh found no workspace coord/ above $ROOT"
[ -d "$COORD" ] || fail "coord/ does not exist: $COORD"
SYSROOT=${N1_SYSROOT:-$ROOT/../build/sysroot}
[ -d "$SYSROOT" ] || fail "sysroot missing at $SYSROOT (set N1_SYSROOT; build it first)"
[ -f "$SYSROOT/System/Library/Kernels/kernel" ] ||
    fail "no kernel at $SYSROOT/System/Library/Kernels/kernel"
command -v qemu-system-x86_64 >/dev/null 2>&1 ||
    fail "qemu-system-x86_64 not on PATH"
command -v mtype >/dev/null 2>&1 ||
    fail "mtools (mtype) not on PATH (needed to read loader.log from the ESP)"
FW=${QEMU_FW_DIR:-/opt/homebrew/share/qemu}
[ -f "$FW/edk2-x86_64-code.fd" ] && [ -f "$FW/edk2-i386-vars.fd" ] ||
    fail "OVMF firmware missing under $FW (set QEMU_FW_DIR)"

SLOT=
BUILDLOCK="$COORD/buildlock"
release_locks() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner"
        rmdir "$COORD/$SLOT" 2>/dev/null || true
        SLOT=
    fi
    # Only ever remove a build lock we took ourselves.
    if [ -f "$BUILDLOCK/owner" ] &&
       grep -q "^N1 $$ " "$BUILDLOCK/owner" 2>/dev/null; then
        rm -rf "$BUILDLOCK"
    fi
}
trap release_locks EXIT HUP INT TERM

# --- build lock (bounded wait), held only across the image build -----------
tries=0
until mkdir "$BUILDLOCK" 2>/dev/null; do
    tries=$((tries + 1))
    [ "$tries" -le 120 ] ||
        fail "timed out after 1800s waiting for build lock $BUILDLOCK (owner: $(cat "$BUILDLOCK/owner" 2>/dev/null || echo none))"
    sleep 15
done
printf 'N1 %s mkimage real build\n' "$$" > "$BUILDLOCK/owner"

rm -rf "$P"
mkdir -p "$P"
tools/mkimage.sh --root "$SYSROOT" --format real --verify \
    --kernel "$SYSROOT/System/Library/Kernels/kernel" \
    -o "$P/stick.img" > "$P/image.log" 2>&1 ||
    fail "mkimage.sh --format real failed (see $P/image.log)"
[ -f "$P/stick.img" ] || fail "mkimage left no $P/stick.img (see $P/image.log)"
rm -rf "$BUILDLOCK"

# --- pre-boot HFS root snapshot: the userland marker files must be absent ---
# (they are created by the booted system only; if staging ever adds them,
# this gate can no longer attribute them to the guest and must say so.)
GUEST_MARKERS='/private/var/run/.systemStarterRunning
/private/var/run/utmpx
/private/var/db/launchd.db/com.apple.launchd/overrides.plist'
printf '%s\n' "$GUEST_MARKERS" > "$P/guest-markers.txt"
python3 - "$P/stick.img" "$P/hfs-pre.txt" > "$P/hfs-pre.log" 2>&1 <<'PY' || fail "cannot snapshot pre-boot HFS root entries of $P/stick.img (see $P/hfs-pre.log)"
import sys
from pathlib import Path
sys.path.insert(0, "tools/image")
import disk
import hfs

img = Path(sys.argv[1])
parts = disk.parse_mbr(img.read_bytes())
hfs_idx = [p["index"] for p in parts if p["type"] == disk.APPLE_HFS_TYPE]
if len(hfs_idx) != 1:
    sys.exit("expected exactly one 0xAF slice, found %r" % hfs_idx)
info = hfs.verify_hfs_image(img, slice_index=hfs_idx[0])
entries = info.get("entries", {})
Path(sys.argv[2]).write_text("".join(k + "\n" for k in sorted(entries)))
print("hfs-pre: %d entries, 0xAF slice index %d" % (len(entries), hfs_idx[0]))
PY
for marker in $GUEST_MARKERS; do
    if grep -Fxq "$marker" "$P/hfs-pre.txt"; then
        fail "guest marker $marker is already staged in the image; cannot prove the booted system wrote it"
    fi
done

# --- bootslot (bounded wait; slots .1/.2 only) ------------------------------
tries=0
while [ -z "$SLOT" ]; do
    for n in 1 2; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then
            SLOT=bootslot.$n
            break
        fi
    done
    [ -n "$SLOT" ] && break
    tries=$((tries + 1))
    held=$(for n in 1 2; do printf ' slot%s=%s' "$n" "$(cat "$COORD/bootslot.$n/owner" 2>/dev/null || echo '?')"; done)
    [ "$tries" -le 90 ] ||
        fail "timed out after 1800s waiting for bootslot.1/.2 in $COORD ($held)"
    sleep 20
done
printf 'N1 %s %s vmstick\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "N1-vmstick: took $SLOT, stick image built (see $P/image.log)"

# --- no-serial USB-stick boot + late QMP screendump --------------------------
cp "$FW/edk2-i386-vars.fd" "$P/vars.fd"
python3 - "$P" "${N1_BOOT_SECS:-150}" "$FW" <<'PY' > "$P/boot.log" 2>&1 || fail "USB-stick boot/QMP screendump failed (see $P/boot.log)"
import os
import signal
import socket
import subprocess
import sys
import time

out, secs, fw = sys.argv[1], int(sys.argv[2]), sys.argv[3]
root = os.getcwd()
stick = stick_path = os.path.join(root, out, "stick.img") \
    if not os.path.isabs(out) else os.path.join(out, "stick.img")
vars_fd = os.path.join(os.path.dirname(stick_path), "vars.fd")
shot = os.path.join(os.path.dirname(stick_path), "screen.ppm")
qmp_sock = os.path.join(os.path.dirname(stick_path), "qmp.sock")
try:
    os.unlink(qmp_sock)
except FileNotFoundError:
    pass

args = [
    "qemu-system-x86_64", "-machine", "q35", "-cpu", "Skylake-Client",
    "-m", "2G", "-smp", "4", "-display", "none", "-no-reboot", "-no-shutdown",
    "-drive", "if=pflash,format=raw,readonly=on,file=%s/edk2-x86_64-code.fd" % fw,
    "-drive", "if=pflash,format=raw,file=%s" % vars_fd,
    "-device", "qemu-xhci,id=xhci",
    "-drive", "if=none,id=stick,format=raw,file=%s" % stick_path,
    "-device", "usb-storage,bus=xhci.0,drive=stick,bootindex=0",
    "-device", "virtio-rng-pci", "-serial", "none",
    "-qmp", "unix:%s,server=on,wait=off" % qmp_sock,
]
with open(os.path.join(os.path.dirname(stick_path), "qemu.log"), "wb") as log:
    p = subprocess.Popen(args, stdout=log, stderr=subprocess.STDOUT)
    try:
        time.sleep(secs)
        s = None
        for _ in range(100):
            try:
                s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                s.connect(qmp_sock)
                break
            except OSError:
                time.sleep(0.2)
        if s is None:
            raise RuntimeError("no QMP socket on " + qmp_sock)
        f = s.makefile("rb")

        def qmp(cmd):
            s.sendall((cmd + "\n").encode())
            while True:
                line = f.readline()
                if not line:
                    raise RuntimeError("QMP closed the connection")
                if b'"return"' in line or b'"error"' in line:
                    return line.decode("utf-8", "replace")

        qmp('{"execute": "qmp_capabilities"}')
        reply = qmp('{"execute": "screendump", "arguments": {"filename": "%s"}}' % shot)
        print("QMP-SCREENDUMP=" + reply.strip())
        s.close()
        for _ in range(50):
            if os.path.exists(shot) and os.path.getsize(shot) > 0:
                break
            time.sleep(0.2)
        if not os.path.exists(shot) or os.path.getsize(shot) == 0:
            raise RuntimeError("QMP screendump produced no PPM")
        print("N1: screendump %s (%d bytes) after %ds no-serial USB boot"
              % (shot, os.path.getsize(shot), secs))
    finally:
        p.send_signal(signal.SIGTERM)
        try:
            p.wait(timeout=15)
        except subprocess.TimeoutExpired:
            p.kill()
            p.wait(timeout=10)
PY
[ -s "$P/screen.ppm" ] || fail "no framebuffer dump (see $P/boot.log)"

# --- read the black box back from the ESP ------------------------------------
ESP_OFF=$(python3 - "$P/stick.img" <<'PY'
import struct
import sys

with open(sys.argv[1], "rb") as fh:
    mbr = fh.read(512)
if len(mbr) < 512 or mbr[510:512] != b"\x55\xaa":
    sys.exit(1)
for i in range(4):
    entry = mbr[446 + 16 * i:446 + 16 * i + 16]
    if entry[4] == 0x0B:  # FAT16 ESP in the --format real MBR layout
        print(struct.unpack_from("<I", entry, 8)[0] * 512)
        break
else:
    sys.exit(1)
PY
) || fail "no 0x0B ESP partition in $P/stick.img (MBR)"

MTOOLS_SKIP_CHECK=1 mtype -i "$P/stick.img@@$ESP_OFF" "::/ravyn/loader.log" \
    > "$P/loader.log" 2> "$P/read.err" ||
    fail "cannot read ravyn/loader.log from the ESP (see $P/read.err)"
[ -s "$P/loader.log" ] || fail "ravyn/loader.log is empty (see $P/read.err)"

# Per-check: each expected loader line must be present (never a total).
while IFS= read -r want; do
    [ -n "$want" ] || continue
    case "$want" in \#*) continue ;; esac
    grep -aF "$want" "$P/loader.log" > /dev/null ||
        fail "missing '$want' in $P/loader.log"
done < tools/tests/N1-vmstick.host.txt

if grep -a '[loader] ERROR:\|[loader] FATAL:' "$P/loader.log" > /dev/null; then
    fail "loader.log contains an ERROR/FATAL line: $(grep -a -m1 '[loader] ERROR:\|[loader] FATAL:' "$P/loader.log")"
fi
cmdline=$(grep -a '^\[loader\] INFO: kernel command line:' "$P/loader.log" | tail -1)
case "$cmdline" in
    *serial=3*) fail "no-UART boot still passed serial=3 to XNU: '$cmdline'" ;;
    *rd=md0*) fail "real-profile boot passed rd=md0 (RAM-disk root): '$cmdline'" ;;
esac
mm_count=$(grep -ac '^\[loader\] NOTE: mm ' "$P/loader.log")
[ "$mm_count" -ge 1 ] || fail "no memory-map NOTE lines in $P/loader.log"

# --- the frame must be the login GUI, not the root-wait screen -------------
grep -aF 'geometry=1280x800' "$P/loader.log" > /dev/null ||
    fail "loader GOP geometry is not 1280x800 (see $P/loader.log)"
size=$(python3 - "$P/screen.ppm" <<'PY'
import sys

with open(sys.argv[1], "rb") as fh:
    head = fh.read(64).split()
print(head[1].decode() + "x" + head[2].decode() if head[:1] == [b"P6"] else "bad-ppm")
PY
)
[ "$size" = 1280x800 ] ||
    fail "framebuffer is $size (expected 1280x800 GUI; OVMF banner is 640x480)"

# --- decisive signal: guest-written files on the HFS root -------------------
python3 - "$P/stick.img" "$P/guest-markers.txt" "$P/hfs-post.txt" \
    > "$P/hfs-readback.log" 2>&1 <<'PY' || fail "HFS root read-back after boot failed or guest files are missing (see $P/hfs-readback.log and $P/hfs-post.txt): root device was not mounted rw / userland never ran"
import struct
import sys
from pathlib import Path
sys.path.insert(0, "tools/image")
import disk
import hfs

img = Path(sys.argv[1])
markers = [l.strip() for l in Path(sys.argv[2]).read_text().splitlines() if l.strip()]
out = Path(sys.argv[3])
raw = img.read_bytes()
parts = disk.parse_mbr(raw)
hfs_parts = [p for p in parts if p["type"] == disk.APPLE_HFS_TYPE]
if len(hfs_parts) != 1:
    out.write_text("FAIL: expected one 0xAF slice, found %d\n" % len(hfs_parts))
    sys.exit(1)
part = hfs_parts[0]
vol = bytearray(raw[part["offset"]:part["offset"] + part["size"]])
# The guest was SIGTERMed dirty: primary header has the unmounted mask
# clear and the alternate header is stale.  Sync the alternate from the
# primary and restore the mask on this throwaway copy only, so the
# strict host verifier can parse the guest's catalog.
prim = bytearray(vol[1024:1536])
attrs = struct.unpack_from(">I", prim, 4)[0]
struct.pack_into(">I", prim, 4, attrs | hfs.K_HFS_VOLUME_UNMOUNTED_MASK)
vol[1024:1536] = prim
alt = len(vol) - 1024
vol[alt:alt + 512] = prim
tmp = img.with_name(img.name + ".readback.hfs")
try:
    tmp.write_bytes(bytes(vol))
    info = hfs.verify_hfs_image(tmp)
finally:
    try:
        tmp.unlink()
    except OSError:
        pass
entries = info.get("entries", {})
lines = ["entries=%d slice_index=%d" % (len(entries), part["index"])]
missing = []
for m in markers:
    if m in entries:
        lines.append("PRESENT %s size=%d" % (m, entries[m].size))
    else:
        lines.append("MISSING %s" % m)
        missing.append(m)
out.write_text("".join(l + "\n" for l in lines))
print("\n".join(lines))
sys.exit(1 if missing else 0)
PY

# XNU's root-wait screen is a full-frame exact #bfbfbf grey (99.56% of
# pixels on the known screendump).  A non-black frame is NOT proof of
# login — this grey frame passes fbcheck.py — so fail on it explicitly.
grey=$(python3 - "$P/screen.ppm" <<'PY'
import sys
sys.path.insert(0, "tools")
import fbcheck

w, h, px = fbcheck.read_ppm(sys.argv[1])
print("%.4f" % (px.count(b"\xbf\xbf\xbf") / float(w * h)))
PY
)
python3 - "$grey" <<'PY' || fail "framebuffer is XNU's root-wait screen (#bfbfbf grey share $grey > 0.99: 'Still waiting for root device', root never mounted)"
import sys
sys.exit(0 if float(sys.argv[1]) <= 0.99 else 1)
PY
python3 tools/fbcheck.py "$P/screen.ppm" --min-nonblack 0.10 \
    > "$P/fbcheck.txt" 2>&1 ||
    fail "framebuffer is blank (see $P/fbcheck.txt)"


release_locks
trap - EXIT HUP INT TERM
echo "N1-vmstick PASS: no-serial USB-stick boot left $(wc -l < "$P/loader.log") loader.log lines ($mm_count memmap notes) on the ESP, reached the 1280x800 GUI console (grey share $grey), and the guest wrote its marker files to the HFS root: $(grep -c '^PRESENT ' "$P/hfs-post.txt")/$(wc -l < "$P/guest-markers.txt" | tr -d ' ') present (see $P/hfs-post.txt, $P/stick.img)"
