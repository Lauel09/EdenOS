#!/bin/sh
# E2 step 2 gate: the guest publishes /dev/disk1 and /dev/disk1s1 for the
# second attached AHCI disk under rd=md0.
#
# Expected names come from Apple's IOMediaBSDClient:
#   IOStorageFamily/IOMediaBSDClient.cpp:3557-3586 publishes
#   "disk<anchorID><slicePath>", and :3210-3262 allocates anchor IDs from 0;
#   partition schemes set location "1" (IOFDiskPartitionScheme.cpp:529-533),
#   giving disk1s1 for the second whole media.
# Ravyn defect fixed: RavynAHCIPort.cpp used the stale PxSIG reset value
# (0xffffffff) before COMRESET and skipped a present ATA disk.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=$ROOT/out/E2-disknodes-gate
P=$OUT/boot
fail() { echo "E2-disknodes FAIL: $*" >&2; exit 1; }

# --- Lane A8 arm64 path (default): same topology question on the arm64 ---
# guest: HFS root on AHCI port 0 (ladder boot) plus a second MBR+FAT32 AHCI
# data disk on port 1, driven through A64-interactive.py mode e2.  Anchor
# expectations: tools/tests/E2-disknodes.arm64.host.txt.  The x86_64 path
# below is untouched; GATE_ARCH=x86_64 selects it.
if [ "${GATE_ARCH:-arm64}" = arm64 ]; then
  [ "$(df -g "$ROOT" | awk 'NR==2{print $4}')" -ge 10 ] || fail "less than 10 GiB free"
  mkdir -p "$OUT"
  python3 "$ROOT/tools/image/usbdisk.py" data --mb 64 -o "$OUT/data1.img" >/dev/null || \
    fail "data disk image build (see tools/image/usbdisk.py)"
  GATE_OUT="$OUT/boot" GATE_MODE=e2 \
  GATE_EXTRA_QEMU="-drive if=none,id=e2d1,format=raw,file=$OUT/data1.img -device ide-hd,drive=e2d1,bus=ahci0.1" \
    sh "$ROOT/tools/tests/A64-gate-boot.sh" > "$OUT/run.log" 2>&1
  _rc=$?
  P="$OUT/boot"
  [ -f "$P/serial.log" ] || fail "no serial log (see $OUT/run.log)"
  grep -a -q 'A8-END-DEV-81' "$P/serial.log" || fail "guest never reached the ls /dev probe (see $OUT/driver.log)"
  # Per-node checks against the committed expected file (driver-logged
  # A8-DISK lines come from the ls output slice only, so kernel boot paths
  # like disk0@0 cannot false-positive a whole-disk node).
  for node in $(awk '/^CHECK /{print $2}' "$ROOT/tools/tests/E2-disknodes.arm64.host.txt"); do
    grep -a -q "^A8-DISK $node\$" "$P/driver.log" || fail "/dev/$node missing (driver nodes: $(grep -a '^A8-DISK ' "$P/driver.log" | tr '\n' ' '))"
  done
  [ "$_rc" -eq 0 ] || fail "driver session failed rc=$_rc (see $OUT/driver.log)"
  echo "E2-disknodes PASS (arm64): /dev/disk0, /dev/disk0s1, /dev/disk1, /dev/disk1s1 present (out=$OUT)"
  exit 0
fi

[ "$(df -g "$ROOT" | awk 'NR==2{print $4}')" -ge 10 ] || fail "less than 10 GiB free"
mkdir -p "$OUT"

# The kext build writes into the shared SDK/sysroot; hold the build lock only
# for the build, never across the boot below.
BUILDLOCK="$COORD/buildlock"
BL=0
BL_DEADLINE=$(( $(date +%s) + 600 ))
until mkdir "$BUILDLOCK" 2>/dev/null; do
  [ "$(date +%s)" -lt "$BL_DEADLINE" ] ||
    fail "buildlock busy >600s (owner: $(cat "$BUILDLOCK/owner" 2>/dev/null))"
  sleep 5
done
BL=1
printf 'I2 %s kext build\n' "$$" > "$BUILDLOCK/owner"
if ! sh "$ROOT/tools/tests/E2-build-kext.sh" RavynAHCIPort > "$OUT/build.log" 2>&1; then
  rm -rf "$BUILDLOCK"; BL=0
  fail "AHCI kext build (see $OUT/build.log)"
fi
rm -rf "$BUILDLOCK"; BL=0

python3 "$ROOT/tools/image/usbdisk.py" data --mb 64 -o "$OUT/data0.img" >/dev/null
python3 "$ROOT/tools/image/usbdisk.py" data --mb 64 -o "$OUT/data1.img" >/dev/null

SLOT=
release() {
  [ "$BL" = 0 ] || { rm -rf "$BUILDLOCK"; BL=0; }
  [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; SLOT=; }
}
trap 'release' EXIT HUP INT TERM
SLOT_DEADLINE=$(( $(date +%s) + 600 ))
until [ -n "$SLOT" ]; do
  for n in 1 2; do
    if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT="bootslot.$n"; break; fi
  done
  if [ -z "$SLOT" ]; then
    [ "$(date +%s)" -lt "$SLOT_DEADLINE" ] ||
      fail "no bootslot.1/.2 free within 600s"
    sleep 5
  fi
done
printf 'E2 %s %s disknodes\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"

# Boot with two MBR+FAT32 AHCI disks; wait for IOKit matching to settle.
A4_QEMU_EXTRA="-device ich9-ahci,id=e2ahci \
 -drive if=none,id=e2d0,format=raw,file=$OUT/data0.img \
 -device ide-hd,bus=e2ahci.0,drive=e2d0 \
 -drive if=none,id=e2d1,format=raw,file=$OUT/data1.img \
 -device ide-hd,bus=e2ahci.1,drive=e2d1" \
  sh "$ROOT/tools/xnu-boot.sh" --laptop --no-build --fast --secs 700 \
    --boot-args '-s ahci_debug=1' \
    --serial-input "$ROOT/tools/tests/E2-devlist2.serial.txt" \
    --stop-on 'E2DISK42-DONE' --out "$P" > "$OUT/run.log" 2>&1 || true
release
trap - EXIT HUP INT TERM

[ -f "$P/serial.log" ] || fail "no serial log (see $OUT/run.log)"
grep -a -q 'E2DISK42-DONE' "$P/serial.log" || fail "guest never reached the probe"
grep -a -q 'Published 2 disk nub(s)' "$P/serial.log" || fail "AHCI driver published no nubs"
# Compare per check with the committed expected-values file, not by totals.
for node in $(awk '/^CHECK /{print $2}' "$ROOT/tools/tests/E2-disknodes.host.txt"); do
  grep -a -q "^$node" "$P/serial.log" || fail "/dev/$node missing"
done
find "$OUT" -mindepth 1 -maxdepth 2 \( -name root.img -o -name vars.fd -o -name fat -o -name root -o -name '*.qcow2' \) -exec rm -rf {} +
echo "E2-disknodes PASS: /dev/disk1 and /dev/disk1s1 present (out=$OUT)"
