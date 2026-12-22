#!/bin/sh
# E2 step 4: launchd job body.  Copy the kernel log to the FAT data disk so
# the host can read it back with usbdisk.py read-data.
#
# Two sources are copied, because on macOS they are both part of the boot log:
#   /dev/klog           kernel messages, including "BSD root:" from Apple XNU
#                       (Kernel/xnu/iokit/bsddev/IOKitBSDInit.cpp:527).
#   /var/log/system.log the ASL/syslogd text store: launchd startup and the
#                       login stage, e.g. "login[5]: USER_PROCESS: 5 console"
#                       (SDK asl.3:708 example, :716 $(Sender)[$(PID)] format).
# syslogd drains /dev/klog once it starts, so the first (RunAtLoad) invocation
# snapshots the kernel messages and later (StartInterval) runs add the login
# stage from system.log.  All FAT names fit 8.3: the guest msdosfs does not
# create VFAT long names and rename() there is unreliable.
set -u
BASE=/Volumes/E2
LOG=$BASE/kernel.log
SNAP=$BASE/KLOG.SNAP
mkdir -p "$BASE" || exit 0
# The guest has no kextd/kextload; msdosfs is loaded at boot through the
# staged AHCI personality's OSBundleLibraries (image-only fixture).
[ -x /usr/local/bin/E2-kextload ] && /usr/local/bin/E2-kextload com.apple.filesystems.msdosfs >/dev/null 2>&1
# Disk numbering is not stable across boot configurations and the ESP is also
# writable, so find the data disk by the tag file the test host writes into it.
# There is no umount(1) in the guest: use a separate mount point per candidate.
MNT=$BASE
FOUND=
i=0
for n in 0 1 2 3 4 5 6 7; do
 for s in s1 s2 s3 ''; do
  dev=/dev/disk$n$s
  [ -e "$dev" ] || continue
  case "$i" in
    0) MNT=$BASE ;;
    1) MNT=${BASE}B ;;
    2) MNT=${BASE}C ;;
    *) continue ;;
  esac
  i=$((i+1))
  mkdir -p "$MNT" || continue
  if ! /sbin/mount | grep -q " on $MNT "; then
    /usr/local/bin/mount_msdos "$dev" "$MNT" >/dev/null 2>&1 || continue
  fi
  if [ -f "$MNT/E2DATA.TXT" ]; then FOUND=1; break; fi
 done
 [ -n "$FOUND" ] && break
done
[ -n "$FOUND" ] || exit 0
LOG=$MNT/kernel.log
SNAP=$MNT/KLOG.SNAP
if [ ! -s "$SNAP" ]; then
  /sbin/dmesg > "$SNAP" 2>/dev/null || cat /dev/klog > "$SNAP" 2>/dev/null
fi
{
  echo "=== /dev/klog ==="
  cat "$SNAP" 2>/dev/null
  echo "=== /var/log/system.log ==="
  cat /var/log/system.log 2>/dev/null
} > "$LOG" 2>/dev/null || exit 0
/usr/local/bin/E2-fsync
