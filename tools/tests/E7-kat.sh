#!/bin/bash
# E7 gate: KAT + host-differential fuzz of the corecrypto KPI.
#   E7-kat.sh host [OUT]     build/run the KPI harness on the host, diff vs golden
#   E7-kat.sh guest [OUT]    build for the guest, boot, diff serial output vs golden
# Prints PASS or a specific, observed reason.  Never runs a boot unless asked.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
GOLDEN=$HERE/E7-kat.host.txt
OUT=${2:-out/E7-kat-$(basename "${1:-host}")}
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
mode=${1:?host|guest}
mkdir -p "$OUT"

if [ "$mode" = host ] || [ "$mode" = hostdigests ]; then
    bash "$HERE/E7-kat-build.sh" kpi "$OUT/E7-kat-kpi" || { echo "E7-kat: FAIL build"; exit 1; }
    if [ "$mode" = hostdigests ]; then
        E7_DIGESTS_ONLY=1 "$OUT/E7-kat-kpi" > "$OUT/guest.txt" 2>&1
    else
        "$OUT/E7-kat-kpi" > "$OUT/guest.txt" 2>&1
    fi
    rc=$?
    if [ "$mode" = hostdigests ]; then
        grep -aE '^E7(KAT|FUZZ) (md5|sha)|^E7KAT-DONE' "$GOLDEN" > "$OUT/golden.check.txt"
        GOLDEN=$OUT/golden.check.txt
    fi
else
    BUILD=$ROOT/../build
    TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
    SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
    SYS=$BUILD/sysroot
    E7_SYSROOT=$SDK bash "$HERE/E7-kat-build.sh" kpi "$SYS/usr/local/bin/E7katprobe" \
        "$TOOLS/clang" "$TOOLS/clang++" || { echo "E7-kat: FAIL guest build"; exit 1; }
    chmod 755 "$SYS/usr/local/bin/E7katprobe"
    SLOT=""
    cleanup() { [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }; }
    trap cleanup EXIT HUP INT TERM
    until mkdir "$COORD/bootslot.1" 2>/dev/null || mkdir "$COORD/bootslot.2" 2>/dev/null || mkdir "$COORD/bootslot.3" 2>/dev/null; do sleep 20; done
    for n in 1 2 3; do [ -e "$COORD/bootslot.$n/owner" ] || { SLOT=bootslot.$n; break; }; done
    echo "E7 $(date +%s)" > "$COORD/$SLOT/owner"
    # Only one input line: no later shell echo can interleave with the probe's
    # output.  The probe's own final marker ends the boot.
    printf '/usr/local/bin/E7katprobe\n' > "$OUT/E7-serial.txt"
    tools/xnu-boot.sh --boot-args -s --fast --serial-input "$OUT/E7-serial.txt" \
        --stop-on '^E7KAT-DONE' --secs 600 --out "$OUT/boot" > "$OUT/boot.log" 2>&1
    rc=$?
    cleanup; SLOT=""
    [ "$rc" -eq 0 ] || { echo "E7-kat: FAIL boot rc=$rc (see $OUT/boot.log)"; exit 1; }
    # The serial-input script is echoed by the shell and can interleave with
    # the probe's output, so extract each E7 record anywhere on the line.
    tr -d '\r' < "$OUT/boot/serial.log" \
        | grep -aoE 'E7(KAT|FUZZ) [^[:space:]]+=[0-9a-f]+|E7KAT-DONE' > "$OUT/guest.txt" || {
        echo "E7-kat: FAIL no E7 output in serial log"; exit 1; }
fi

# The KPI implementation under test prints raw debug lines; ignore only those.
grep -avE '^pdcmode_' "$OUT/guest.txt" > "$OUT/guest.clean.txt" || true
# Only compare lines the harness is supposed to emit.
grep -aE '^E7(KAT|FUZZ)|^E7KAT-DONE' "$OUT/guest.clean.txt" > "$OUT/guest.check.txt" || true

if [ "$mode" = guest ] && python3 "$HERE/E7-normalize.py" "$GOLDEN" "$OUT/guest.check.txt" > "$OUT/normalize.txt"; then
    cat "$OUT/normalize.txt"
    if [ "$rc" -ne 0 ]; then
        echo "E7-kat: FAIL harness exit rc=$rc (see $OUT/guest.txt)"
        exit 1
    fi
    exit 0
fi
if diff -u "$GOLDEN" "$OUT/guest.check.txt" > "$OUT/diff.txt"; then
    if [ "$rc" -eq 0 ]; then
        echo "E7-kat: PASS ($(wc -l < "$GOLDEN" | tr -d ' ') checks identical host vs KPI)"
        exit 0
    fi
    echo "E7-kat: FAIL harness exit rc=$rc after all checks matched (see $OUT/guest.txt)"
    exit 1
fi
echo "E7-kat: FAIL host-vs-KPI mismatches ($(grep -c '^[-+]' "$OUT/diff.txt") diff lines, harness rc=$rc):"
grep -E '^[-+][^-+]' "$OUT/diff.txt" | head -20
exit 1
