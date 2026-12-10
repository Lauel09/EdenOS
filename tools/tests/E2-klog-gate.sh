#!/bin/sh
# E2 step 4 gate: a launchd job copies the kernel log (kernel messages plus
# the ASL text store) to the FAT data disk; the host reads it back and checks
# for "BSD root:" and login-stage lines.  Boot is multi-user with a real
# console login, because the login stage is what the gate witnesses.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=$ROOT/out/E2-klog-gate
P=$OUT/boot
BUILD=${BUILD:-$ROOT/../build}
BUILD_SYSROOT=$BUILD/sysroot
export BUILD_SYSROOT
fail() { echo "E2-klog FAIL: $*" >&2; exit 1; }

[ "$(df -g "$ROOT" | awk 'NR==2{print $4}')" -ge 10 ] || fail "less than 10 GiB free"
mkdir -p "$OUT"
sh "$ROOT/tools/tests/E2-build-kext.sh" RavynAHCIPort > "$OUT/build.log" 2>&1 || fail "AHCI kext build"
sh "$ROOT/tools/tests/E2-build-kext.sh" msdosfs >> "$OUT/build.log" 2>&1 || fail "msdosfs kext build"
sh "$ROOT/tools/tests/E2-build-mountmsdos.sh" >> "$OUT/build.log" 2>&1 || fail "mount_msdos build"
sh "$ROOT/tools/tests/E2-build-fsync.sh" >> "$OUT/build.log" 2>&1 || fail "sync helper build"
sh "$ROOT/tools/tests/E2-build-klogcopy.sh" >> "$OUT/build.log" 2>&1 || fail "log job staging"

# Image-only fixture: no kextd in the guest, so declare msdosfs as a library
# of the AHCI kext in the staged image; never edit the source Info.plist.
/usr/bin/python3 - <<'PY'
import plistlib, pathlib, os
base = pathlib.Path(os.environ['BUILD_SYSROOT']) / 'System/Library/Extensions'
a = base / 'RavynAHCIPort.kext/Contents/Info.plist'
with open(a, 'rb') as f: d = plistlib.load(f)
d.setdefault('OSBundleLibraries', {})['com.apple.filesystems.msdosfs'] = '1.0'
with open(a, 'wb') as f: plistlib.dump(d, f)
m = base / 'msdosfs.kext/Contents/Info.plist'
with open(m, 'rb') as f: d = plistlib.load(f)
d['OSBundleCompatibleVersion'] = '1.0'
with open(m, 'wb') as f: plistlib.dump(d, f)
PY

# Tag each data disk so the guest job can tell it apart from the writable ESP.
echo E2DATA > "$OUT/E2DATA.TXT"
python3 "$ROOT/tools/image/usbdisk.py" data --mb 64 \
  --file "$OUT/E2DATA.TXT:E2DATA.TXT" -o "$OUT/data0.img" >/dev/null
python3 "$ROOT/tools/image/usbdisk.py" data --mb 64 \
  --file "$OUT/E2DATA.TXT:E2DATA.TXT" -o "$OUT/data1.img" >/dev/null

SLOT=
release() { [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; SLOT=; }; }
trap 'release' EXIT HUP INT TERM
until [ -n "$SLOT" ]; do
  for n in 1 2 3; do mkdir "$COORD/bootslot.$n" 2>/dev/null && { SLOT="bootslot.$n"; break; }; done
  [ -z "$SLOT" ] && sleep 20
done
printf 'E2 %s %s klog\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
A4_QEMU_EXTRA="-device ich9-ahci,id=e2ahci \
 -drive if=none,id=e2d0,format=raw,file=$OUT/data0.img -device ide-hd,bus=e2ahci.0,drive=e2d0 \
 -drive if=none,id=e2d1,format=raw,file=$OUT/data1.img -device ide-hd,bus=e2ahci.1,drive=e2d1" \
  sh "$ROOT/tools/xnu-boot.sh" --no-build --fast --secs 700 \
    --serial-expect 'login: ' \
    --serial-input "$ROOT/tools/tests/E2-klog.serial.txt" \
    --stop-on 'E2KLOG-DONE-42' --out "$P" > "$OUT/run.log" 2>&1 || true
release
trap - EXIT HUP INT TERM

grep -a -q 'E2KLOG-DONE-42' "$P/serial.log" || fail "guest never reached the login-stage marker"
# AHCI disk numbering differs between boot modes; read back whichever data
# image the guest wrote (the job mounts /dev/disk1s1).
LOG=$OUT/kernel.log
: > "$LOG"
for n in 0 1; do
  if python3 "$ROOT/tools/image/usbdisk.py" read-data "$OUT/data$n.img" kernel.log > "$OUT/data$n.kernel.log" 2>/dev/null && [ -s "$OUT/data$n.kernel.log" ]; then
    cat "$OUT/data$n.kernel.log" > "$LOG"
    break
  fi
done
[ -s "$LOG" ] || fail "no kernel.log on data disk"
EXP=$ROOT/tools/tests/E2-klog.host.txt
while IFS= read -r line; do
  case "$line" in
    'CHECK '*)   pat=${line#CHECK };   grep -a -F -q -- "$pat" "$LOG" || fail "missing: $pat" ;;
    'CHECKRE '*) pat=${line#CHECKRE }; grep -a -E -q -- "$pat" "$LOG" || fail "missing regex: $pat" ;;
  esac
done < "$EXP"
find "$OUT" -mindepth 1 -maxdepth 2 \( -name root.img -o -name vars.fd -o -name fat -o -name root -o -name '*.qcow2' \) -exec rm -rf {} +
echo "E2-klog PASS: kernel log on FAT disk has BSD root + login stage (out=$OUT)"
