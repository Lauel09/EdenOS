#!/bin/sh
# E6 stretch: boot-args round trip.  The loader stages \boot-args on the ESP,
# appends it to boot_args.CommandLine and publishes the same string as the
# /chosen/boot-args DT property.  A guest `sysctl kern.bootargs` must return
# exactly the command line the loader handed XNU (Apple: PE_boot_args(),
# pexpert/i386/pe_bootargs.c:32-35).
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
RT=$(sh tools/find-rt.sh "$ROOT")
COORD=$RT/coord
P=out/E6-bootargs
[ "${1:-}" = --out-prefix ] && P=$2
TOKEN="E6ROUNDTRIP=$((6*7))"

./tools/bootloader/build.sh -o tools/bootloader/BOOTX64.EFI > "$P-loader.log" 2>&1 || {
    echo "E6-bootargs FAIL: loader build (see $P-loader.log)"; exit 1; }
rm -f tools/bootloader/*.o
sh tools/tests/E6-build-dtprobe.sh > "$P-probe.log" 2>&1 || {
    echo "E6-bootargs FAIL: probe build (see $P-probe.log)"; exit 1; }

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
echo "E6 $(date +%s) E6-bootargs" > "$COORD/$SLOT/owner"

if tools/xnu-boot.sh --laptop --no-build --fast --secs 600 \
        --boot-args "$TOKEN" \
        --serial-input tools/tests/E6-bootargs-serial.txt \
        --serial-expect 'login: ' --stop-on 'E6-BA-DONE' \
        --out "$P" > "$P-run.log" 2>&1; then
    :
else
    echo "E6-bootargs FAIL: boot script failed (see $P-run.log)"
    release; exit 1
fi
release
trap - EXIT HUP INT TERM

S="$P/serial.log"
grep -aq 'E6-BA-DONE' "$S" || { echo "E6-bootargs FAIL: probe never finished (see $S)"; exit 1; }
esp=$(grep -a 'ESP boot-args: ' "$S" | tail -1 | tr -d '\r' | sed 's/^.*ESP boot-args: //')
case "$esp" in
    *"$TOKEN"*) ;;
    *) echo "E6-bootargs FAIL: loader ESP string '$esp' lacks '$TOKEN' (see $S)"; exit 1 ;;
esac
cmdline=$(grep -a 'kernel command line: ' "$S" | tail -1 | tr -d '\r' | sed 's/^.*kernel command line: //')
case "$cmdline" in
    *"$TOKEN"*) ;;
    *) echo "E6-bootargs FAIL: loader command line lacks '$TOKEN': '$cmdline'"; exit 1 ;;
esac
guest=$(grep -a '^kern.bootargs: ' "$S" | tail -1 | tr -d '\r' | sed 's/^kern.bootargs: //')
[ "$guest" = "$cmdline" ] || {
    echo "E6-bootargs FAIL: sysctl '$guest' != loader '$cmdline'"; exit 1; }
# The DT property must carry the ESP file string itself (not the built-in
# flags), UTF-8/NUL included; its length is token length + 1.
n=$(( ${#esp} + 1 ))
grep -aq "E6DT PROP /chosen boot-args data $n" "$S" || {
    echo "E6-bootargs FAIL: /chosen/boot-args is not $n bytes (see $S)"; exit 1; }
rm -rf "$P/root.img" "$P/vars.fd" "$P/fat" "$P/root"
echo "E6-bootargs PASS: '$guest' == loader command line; /chosen/boot-args $n bytes (out: $P)"
exit 0
