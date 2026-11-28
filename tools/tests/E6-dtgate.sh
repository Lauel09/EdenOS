#!/bin/sh
# E6 device-tree census gate: boot the guest with our loader, run E6-dtprobe
# in the guest (the `ioreg -p IODeviceTree -l` equivalent for this userland),
# and compare every node/property with the cited expected-values file.
# Prints PASS or a specific, observed reason; exit 0/1.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
RT=$(sh tools/find-rt.sh "$ROOT")
COORD=$RT/coord
ID=E6
P=out/E6-dt
[ "${1:-}" = --out-prefix ] && P=$2
FAIL=0

# Host side: verify every census citation and regenerate the query file.
sh tools/tests/E6-dt-census.sh || exit 1

# Build the loader under test and the guest probe.
./tools/bootloader/build.sh -o tools/bootloader/BOOTX64.EFI > "$P-loader.log" 2>&1 || {
    echo "E6-dt FAIL: loader build (see $P-loader.log)"; exit 1; }
rm -f tools/bootloader/*.o
sh tools/tests/E6-build-dtprobe.sh > "$P-probe-build.log" 2>&1 || {
    echo "E6-dt FAIL: probe build (see $P-probe-build.log)"; exit 1; }

# Shared boot slot (COMMON.md section 2).
SLOT=
release() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
        rmdir "$COORD/$SLOT" 2>/dev/null || true
        SLOT=
    fi
}
trap release EXIT HUP INT TERM
while :; do
    if mkdir "$COORD/bootslot.1" 2>/dev/null; then SLOT=bootslot.1; break; fi
    if mkdir "$COORD/bootslot.2" 2>/dev/null; then SLOT=bootslot.2; break; fi
    if mkdir "$COORD/bootslot.3" 2>/dev/null; then SLOT=bootslot.3; break; fi
    sleep 20
done
echo "$ID $(date +%s) E6-dtgate" > "$COORD/$SLOT/owner"

if tools/xnu-boot.sh --laptop --no-build --fast --secs 600 \
        --serial-input tools/tests/E6-dt-serial.txt \
        --serial-expect 'login: ' --stop-on 'E6-DT-DONE' \
        --out "$P" > "$P-run.log" 2>&1; then
    :
else
    echo "E6-dt FAIL: boot script failed (see $P-run.log)"
    release
    exit 1
fi
release
trap - EXIT HUP INT TERM

S="$P/serial.log"
grep -aq 'E6-DT-DONE' "$S" || { echo "E6-dt FAIL: probe never completed (see $S)"; exit 1; }
grep -a '^E6DT ' "$S" | tr -d '\r' | sort > "$P/guest.txt"

PRESENT=0
MISSING=0
OPTIONAL=0
BOOTTIME=0
: > "$P/mismatch.txt"
while IFS= read -r row; do
    want=${row%% | *}
    case "$want" in
        *' data optional') OPTIONAL=$((OPTIONAL + 1)); continue ;;
        *' data boot-time')
            marker='E6-DRIVER count=[1-9][0-9]*'
            case "$want" in *guid*) marker='E6-CFG count=[1-9][0-9]*' ;; esac
            if grep -aq "$marker" "$S"; then
                BOOTTIME=$((BOOTTIME + 1))
            else
                MISSING=$((MISSING + 1))
                echo "$want (loader never published a Driver- entry)" >> "$P/mismatch.txt"
            fi
            continue ;;
        *' -') want=${want% -} ;;
    esac
    if grep -Fq "$want" "$P/guest.txt"; then
        PRESENT=$((PRESENT + 1))
    else
        MISSING=$((MISSING + 1))
        echo "$want" >> "$P/mismatch.txt"
    fi
done < tools/tests/E6-dt-census.expected.txt

echo "E6-dt census: $PRESENT present, $BOOTTIME boot-time, $OPTIONAL optional, $MISSING missing (out: $P)"
if [ "$MISSING" -ne 0 ]; then
    echo "E6-dt FAIL: $MISSING DT row(s) missing:"
    sed -n '1,30p' "$P/mismatch.txt"
    exit 1
fi
# A boot that reached the probe also proves the handoff video form logged.
grep -aq 'E6-VIDEO extended=1 legacy=0' "$S" ||
    { echo "E6-dt FAIL: no extended Boot_Video handoff marker (see $S)"; exit 1; }
rm -rf "$P/root.img" "$P/vars.fd" "$P/fat" "$P/root"
echo "E6-dt PASS: all $((PRESENT)) cited IODeviceTree rows present; extended Boot_Video supplied"
exit 0
