#!/bin/sh
# Y9-boot.sh -- run one guest boot with a shared QEMU bootslot held, in the
# FOREGROUND, then release the slot and drop the large disk images.
#
# Usage:  tools/tests/Y9-boot.sh <label> <command> [args ...]
#
# <label> is only used for a log line and for the cleanup glob out/Y9-<label>*.
# The <command> is typically tools/xnu-boot.sh or one of the regression-floor
# gate scripts.  serial.log / host.log in the --out directory are preserved;
# root.img, vars.fd, fat/ and root/ are removed as soon as the boot ends.
set -u

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
RT=$("$ROOT/tools/find-rt.sh" "$ROOT") || {
    echo "Y9-boot: find-rt failed" >&2; exit 1; }
COORD="$RT/coord"
LABEL=${1:?Y9-boot: need a label}
shift
[ "$#" -gt 0 ] || { echo "Y9-boot: need a command" >&2; exit 2; }

cd "$ROOT" || exit 1

# Take one of the three bootslots (the atomic mkdir is the lock).
SLOT=""
while [ -z "$SLOT" ]; do
    for n in 1 2 3; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then
            SLOT=$n
            echo "Y9 $(date +%s)" > "$COORD/bootslot.$n/owner"
            break
        fi
    done
    [ -z "$SLOT" ] && sleep 20
done
echo "Y9-boot: label=$LABEL bootslot=$SLOT pid=$$ start=$(date +%s)"

# Disk guard (COMMON.md section 2).
free=$(df -g "$RT" | awk 'NR==2{print $4}')
echo "Y9-boot: free before=$free GB"
if [ "${free:-0}" -lt 10 ] 2>/dev/null; then
    echo "Y9-boot: under 10 GB free, waiting 300 s" >&2
    sleep 300
fi

set +e
"$@"
rc=$?
set -e

# Always release the slot and drop the big per-boot scratch files.
rm -f "$COORD/bootslot.$SLOT/owner"
rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true
rm -rf out/Y9-$LABEL*/root.img out/Y9-$LABEL*/vars.fd \
       out/Y9-$LABEL*/fat out/Y9-$LABEL*/root 2>/dev/null || true
echo "Y9-boot: label=$LABEL rc=$rc end=$(date +%s) slot released"
exit $rc
