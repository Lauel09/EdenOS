#!/bin/sh
# E2 step 3 gate (WIP — blocked on in-guest kext loading, see relay note).
# Once msdosfs.kext registers "msdos" at boot, this boots two AHCI data disks,
# mounts /dev/disk1s1 with mount_msdos, and writes/reads a test file back.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=$ROOT/out/E2-msdos-gate
P=$OUT/boot
BUILD=${BUILD:-$ROOT/../build}
BUILD_SYSROOT=$BUILD/sysroot
export BUILD_SYSROOT
fail() { echo "E2-msdos FAIL: $*" >&2; exit 1; }

mkdir -p "$OUT"
sh "$ROOT/tools/tests/E2-build-kext.sh" msdosfs > "$OUT/build.log" 2>&1 || fail "msdosfs kext build"
sh "$ROOT/tools/tests/E2-build-kext.sh" RavynAHCIPort >> "$OUT/build.log" 2>&1 || fail "AHCI kext build"
sh "$ROOT/tools/tests/E2-build-mountmsdos.sh" >> "$OUT/build.log" 2>&1 || fail "mount_msdos build"
python3 "$ROOT/tools/image/usbdisk.py" data --mb 64 -o "$OUT/data0.img" >/dev/null
python3 "$ROOT/tools/image/usbdisk.py" data --mb 64 -o "$OUT/data1.img" >/dev/null

# Image-only fixture: the guest has no kextd, so KextManagerLoadKextWithIdentifier
# (and mount_msdos's /sbin/kextload fallback) cannot load msdosfs on demand.
# Declare it as a dependency of the AHCI kext in the *staged image* (never in
# the source tree): IOKit then loads it while resolving the AHCI personality.
/usr/bin/python3 - <<'PY'
import plistlib, pathlib
base = pathlib.Path(__import__('os').environ['BUILD_SYSROOT']) / 'System/Library/Extensions'
a = base / 'RavynAHCIPort.kext/Contents/Info.plist'
with open(a, 'rb') as f: d = plistlib.load(f)
d.setdefault('OSBundleLibraries', {})['com.apple.filesystems.msdosfs'] = '1.0'
with open(a, 'wb') as f: plistlib.dump(d, f)
m = base / 'msdosfs.kext/Contents/Info.plist'
with open(m, 'rb') as f: d = plistlib.load(f)
d['OSBundleCompatibleVersion'] = '1.0'
with open(m, 'wb') as f: plistlib.dump(d, f)
PY

cat > "$OUT/serial.txt" <<'EOF'
i=0
while [ ! -e /dev/disk1s1 ] && [ $i -lt 12 ]; do sleep 10; i=$((i+1)); done
echo E2DISKS=$(ls /dev/disk*)
mkdir -p /Volumes/E2
/usr/local/bin/mount_msdos /dev/disk1s1 /Volumes/E2
echo E2MSDOSRC=$?
echo e2msdoswrite > /Volumes/E2/e2probe.txt
cat /Volumes/E2/e2probe.txt
echo E2MSDOS$((6*7))-DONE
EOF

SLOT=
release() { [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; SLOT=; }; }
trap 'release' EXIT HUP INT TERM
until [ -n "$SLOT" ]; do
  for n in 1 2 3; do mkdir "$COORD/bootslot.$n" 2>/dev/null && { SLOT="bootslot.$n"; break; }; done
  [ -z "$SLOT" ] && sleep 20
done
printf 'E2 %s %s msdos\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
A4_QEMU_EXTRA="-device ich9-ahci,id=e2ahci \
 -drive if=none,id=e2d0,format=raw,file=$OUT/data0.img -device ide-hd,bus=e2ahci.0,drive=e2d0 \
 -drive if=none,id=e2d1,format=raw,file=$OUT/data1.img -device ide-hd,bus=e2ahci.1,drive=e2d1" \
 sh "$ROOT/tools/xnu-boot.sh" --laptop --no-build --fast --secs 700 --boot-args '-s' \
    --serial-input "$OUT/serial.txt" --stop-on 'E2MSDOS42-DONE' --out "$P" > "$OUT/run.log" 2>&1 || true
release
trap - EXIT HUP INT TERM

[ -f "$P/serial.log" ] || fail "no serial log"
for check in $(awk '/^CHECK /{print $2}' "$ROOT/tools/tests/E2-msdos.host.txt"); do
  grep -a -q "^$check" "$P/serial.log" || fail "$check missing (see serial.log)"
done
echo "E2-msdos PASS"
